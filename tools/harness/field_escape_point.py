#!/usr/bin/env python3
"""Where the Escape Rope leads after 693 (script-commands/600-699.md, Command 693; field-movement.md, From the party menu; O146).
As bag_use_rope.py does, from `grass-jit.dst` with the zone header's map type 3 and bit 14 (a cave), USE on an Escape
Rope from the field bag; before the USE, save section 6's record 4 (+ 0x50, 5 words) is written as 693 writes it:
(Z, 0xFFFFFFFF, X, Y, 1) with one of the ROM's two uses, (33, 58, 714) or (266, 762, 714). A case with the record left
as it is shows where the rope leads without. Prints, by case, the record and the location (0x0227F430, 5 words: zone,
warp, x, y, z) after the warp. About 1 min a case, without the JIT. usage: run.sh field_escape_point.py ROM STATE.dst

Seen (2026-12-11) from grass-jit.dst: left as it was, the record (411, -1, 105, 876, 0) and the rope's warp on frame
289 to (411, -1, 105, 876, 0); written for (33, 58, 714) and (266, 762, 714), the warp on frame 289 to (33, -1, 58,
714, 1) and (266, -1, 762, 714, 1).
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
import bag_use as bu  # noqa: E402
import script_marsh as sm  # noqa: E402

FIELD, RECORD = 6, 0x50
FRAMES = 650
CASES = [None, (33, 58, 714), (266, 762, 714)]
NO_WARP = 0xFFFFFFFF
FACING_DOWN = 1


def run(nds: Nds, state: str, point: tuple | None) -> None:
    r = bu.Run(nds, None)

    def cave() -> None:
        a = bu.ZONES + 24 * bu.ROUTE + 0x16
        nds.w16(a, nds.u16(a) & ~0x7F | 3 | 0x4000)
        if point is not None:
            zone, x, z = point
            nds.write(sm.section(nds, FIELD) + RECORD, struct.pack("<5I", zone, NO_WARP, x, z, FACING_DOWN))

    r.start(state, [(bu.ESCAPE_ROPE, 3)], cave)
    record = struct.unpack("<5I", nds.read(sm.section(nds, FIELD) + RECORD, 20))
    r.to_use()
    where = nds.read(bu.LOCATION, 20)
    moved = None
    for f in range(1, FRAMES + 1):
        if f <= 2:
            nds.hold("a")
        else:
            nds.hold()
        nds.run(1)
        if moved is None and nds.read(bu.LOCATION, 20) != where:
            moved = f
    print(f"point {point}: record {record}; after frame {moved} at", struct.unpack("<5i", nds.read(bu.LOCATION, 20)),
          flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    for point in CASES:
        run(nds, sys.argv[2], point)
    return 0


if __name__ == "__main__":
    sys.exit(main())
