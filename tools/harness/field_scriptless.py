#!/usr/bin/env python3
"""Which person a script's local id names when two share it (game-scripts.md, People named by id). Route 201 (zone
342) has two people with id 5: the professor (event 5, script 15) and event 7 (script 0xFFFF). From the house state
of script_commands.py, the test-bed script after 73 is rewritten to clear the professor's flag 0x178, warp to zone
342 (190), count 60 frames (3), then 94 on id 5 with one step right (action 15), 95, a cry and the end.

At the 94 and at the cry, every person record in use (from 0x022A1A18, 0x128 bytes each, bit 0 of the status word)
with local id 5 is read: its status word (+0) and tile x and z (+0x58, +0x60). Predicted: the record with status bit
0x02000000 clear moves one tile right and the one with it set stays. Then again, with the bit swapped between the
two records as the 94 starts: now the other one moves, though the professor comes first in the array.
Prints one line a case, exits 1 if any differs. About 30 s. usage: run.sh tools/harness/field_scriptless.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, RECORD_SIZE, MOST_RECORDS = 0x022A1A18, 0x128, 48
IN_USE, NO_SCRIPT = 0x1, 0x02000000
ROUTE_201, PROFESSOR_FLAG, ID = 342, 0x178, 5
CLEAR_FLAG, WARP, COUNT, MOVE, WAIT_MOVES, CRY, END = 31, 190, 3, 94, 95, 76, 2
WALK_RIGHT, LIST_END = 15, 0xFE


def named(nds: Nds) -> dict[int, tuple[int, int, int]]:
    """Record address -> (status, x, z) of every record in use with local id ID."""
    out = {}
    for k in range(MOST_RECORDS):
        r = RECORDS + RECORD_SIZE * k
        status = nds.u32(r)
        if status & IN_USE and nds.u32(r + 8) == ID:
            out[r] = (status, *struct.unpack("<ii", nds.read(r + 0x58, 4) + nds.read(r + 0x60, 4)))
    return out


def ran(nds: Nds, unmark: bool) -> tuple[dict, dict]:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, done = {}, []
    walk = struct.pack("<HH", WALK_RIGHT, 1) + struct.pack("<HH", LIST_END, 0)

    def on73(addr, size):
        if not done:
            done.append(1)
            # 94 ends 10 bytes on; 95 (2), 76 1 0 (6) and 2 (2) follow: the list is 10 bytes after the 94's end.
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      words(CLEAR_FLAG, PROFESSOR_FLAG) + words(WARP, ROUTE_201, 0, 113, 860, 0)
                      + words(COUNT, 60, 0x8004) + struct.pack("<HHi", MOVE, ID, 10)
                      + words(WAIT_MOVES, CRY, 1, 0, END) + walk)

    def on94(addr, size):
        before = named(nds)
        got["before"] = before
        if unmark:
            for r, (status, _, _) in before.items():
                nds.write(r, struct.pack("<I", status ^ NO_SCRIPT))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, MOVE): on94,
             sc.CRY: lambda a, n: got.setdefault("after", named(nds))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(600):
        if f == 4:
            nds.hold()
        nds.run(1)
        if "after" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got.get("before", {}), got.get("after", {})


def main() -> None:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    bad = 0
    for unmark in (False, True):
        before, after = ran(nds, unmark)
        marked = [r for r, (s, _, _) in before.items() if s & NO_SCRIPT]
        plain = [r for r, (s, _, _) in before.items() if not s & NO_SCRIPT]
        moved = [r for r in before if r in after and after[r][1:] != before[r][1:]]
        want = marked if unmark else plain
        ok = len(before) == 2 and len(marked) == 1 and len(plain) == 1 and moved == want and all(
            after[r][1] == before[r][1] + 1 and after[r][2] == before[r][2] for r in moved)
        bad += not ok
        print(f"{'ok ' if ok else 'BAD'} {'bit swapped' if unmark else 'as placed'}: id {ID} records "
              + ", ".join(f"{r:#x} status {s:#x} at {x},{z}" for r, (s, x, z) in sorted(before.items()))
              + f"; moved {[hex(r) for r in moved]} (predicted {[hex(r) for r in want]})")
    nds.close()
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
