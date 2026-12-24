#!/usr/bin/env python3
"""Checks movement actions 24-31, 106 and 107 (docs/re/game-scripts.md, Movement lists) on the test-bed person in
the rival's house, as tools/harness/script_movement.py does for the others: 94 with a one-entry list, then 95.
Per frame it reads her record's tile (+0x58, +0x5C, +0x60) and facing (+0x28).

- 24-27 and 28-31: the count stays 1 for 66 and 34 frames a repeat, no tile changes, she faces the direction.
- 106: the height tile (+0x5C, in half tiles) two less, facing right. 107: one tile toward +z, facing down. Each takes
  16 frames a repeat; the tile changes on the 94's frame plus 14, with the last of eight steps of the position.
Prints one line a check, exits 1 if any differs. About a minute.
usage: run.sh tools/harness/script_movement_slides.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

HER, ENV = sc.HER_RECORD, sc.ENVIRONMENT
# action: (frames a repeat, facing after, tile change (x, y, z) a repeat)
TABLE = {**{a: (66, a - 24, (0, 0, 0)) for a in range(24, 28)},
         **{a: (34, a - 28, (0, 0, 0)) for a in range(28, 32)},
         106: (16, 3, (0, -2, 0)), 107: (16, 1, (0, 0, 1))}


def tile(nds: Nds) -> tuple[int, int, int]:
    return struct.unpack("<iii", nds.read(HER + 0x58, 12))


def run(nds: Nds, action: int, count: int, frames: int) -> tuple:
    """Returns the 94's frame, the first frame the count is back to 0, the tile and facing at the 94, the frame the
    tile first changed, and the tile and facing at the end."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    lst = struct.pack("<HHHH", action, count, 0xFE, 0)
    frame, at94, before = [0], [None], [None]

    def on73(addr, size):
        at = nds.u32(nds.register("r0") + 8)
        nds.write(at + 2, struct.pack("<HHi", 94, 0, 10) + sc.words(95, 76, 25, 0, 2) + lst)

    def on94(addr, size):
        at94[0] = frame[0]
        before[0] = (tile(nds), nds.u32(HER + 0x28))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 94): on94}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    back = changed = None
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if at94[0] is not None and f > at94[0]:
            if changed is None and tile(nds) != before[0][0]:
                changed = f
            if back is None and nds.u8(ENV + 6) == 0:
                back = f
    for a in hooks:
        nds.hook("exec", a, None)
    return at94[0], back, before[0], changed, tile(nds), nds.u32(HER + 0x28)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for action, (length, faces, step) in TABLE.items():
        for count in (1, 2):
            start, back, before, changed, end, facing = run(nds, action, count, 40 + count * length + 20)
            want = tuple(b + count * s for b, s in zip(before[0], step)) if before else None
            ok = start is not None and back == start + count * length + 2 and end == want and facing == faces
            if any(step):
                ok = ok and changed == start + length - 2
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} action {action} x{count}: 94 at {start}, count 0 at {back}, tile "
                  f"{before and before[0]} to {end} (first change at {changed}), facing {facing}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
