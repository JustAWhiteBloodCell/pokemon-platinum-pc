"""How far below the ground the player is drawn in mud and deep snow (docs/re/field-movement.md, Sunk in mud and snow):
the height the map object adds to its place (+0x98) at each change of its tile, as the player walks over each kind, and
through a tile of deep mud, where five presses free them; and the hop's height then (+0x80). Any wild Pokémon is kept
away. About 1 min. usage: run.sh character_sunk.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_snow_ice as fs  # noqa: E402
import script_surf_encounters as surf  # noqa: E402
from battle_wild import FIELD  # noqa: E402
from nds import Nds  # noqa: E402

TILE, HOP, SUNK, ONE = 0xAC, 0x80, 0x98, 0x1000  # TILE: the behaviours of the tile stood on, high, and stepped onto
DEPTHS = {0xA1: 12, 0xA2: 14, 0xA3: 16, 0xA4: 12, 0xA5: 14, 0xA6: 12, 0xA7: 14}
HOPS = [8, 11, 12, 11, 9, 6, 0]
WALKS = {  # zone, x, z and the keys held, with their frames
    "shallow mud, in and out": (371, 537, 846, (("right", 30), ("left", 60))),
    "marsh, shallow to deep": (504, 45, 32, (("right", 100),)),
    "snow 0xA1": (340, 308, 249, (("right", 90),)),
    "snow 0xA2": (340, 319, 241, (("right", 170),)),
    "snow 0xA3": (340, 304, 248, (("right", 170),)),
    "snow 0xA8": (340, 336, 234, (("right", 60),)),
}
FREED = (371, 531, 844)
PRESSES = (("down", 20), ("", 20)) + tuple((key, n) for way in ("left", "right", "left", "right", "left")
                                           for key, n in ((way, 6), ("", 20))) + (("left", 30),)


def height(nds: Nds, obj: int, at: int) -> float:
    return struct.unpack("<i", nds.read(obj + at, 4))[0] / ONE


def walked(nds: Nds, zone: int, x: int, z: int, plan) -> list[tuple[int, float, float]]:
    """The tile's behaviour, the depth and the hop's height, at each change."""
    obj, rows = fs.start(nds, zone, x, z, False, False), []
    for key, frames in plan:
        nds.hold(*([key] if key else []))
        for _ in range(frames):
            row = (nds.u32(obj + TILE) >> 16 & 0xFF, -height(nds, obj, SUNK), height(nds, obj, HOP))
            if not rows or rows[-1] != row:
                rows.append(row)
            nds.run(1)
    nds.hold()
    return rows


def main() -> int:
    nds, failed = Nds(sys.argv[1], jit=False), 0
    nds.hook("exec", surf.CHECK, lambda addr, size: nds.w32(FIELD, 0))
    for name, (zone, x, z, plan) in WALKS.items():
        rows = walked(nds, zone, x, z, plan)
        ok = all(depth == DEPTHS.get(tile, 0) for tile, depth, _ in rows) and len(rows) > 1
        failed += not ok
        print("ok  " if ok else "FAIL", name, [(hex(tile), depth) for tile, depth, _ in rows], flush=True)
    rows = walked(nds, *FREED, PRESSES)
    deep = [r for r in rows if r[0] == 0xA5]
    ok = [hop for _, depth, hop in deep if hop or depth == 0] == HOPS and all(d == 14 for _, d, h in deep if h)
    failed += not ok
    print("ok  " if ok else "FAIL", "freed", [(hex(tile), depth, hop) for tile, depth, hop in rows], flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
