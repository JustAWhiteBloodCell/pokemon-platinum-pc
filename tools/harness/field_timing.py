#!/usr/bin/env python3
"""Checks the player's movement timings in the harness (docs/re/field-movement.md, Timings).

From grass-jit.dst (Route 201, facing right, open ground left, right and down, two free tiles up then a blocked one),
each case holds keys for a number of frames and traces the player's record every frame: facing, tile x and z, and the
action counter. It then checks the frames on which the facing and the tile change against what field-movement.md
claims. Frame numbers count from the load; the first frame after a load sees no input (field-movement.md).

Prints one line a case and exits 1 if any differs. About 20 s. usage: run.sh tools/harness/field_timing.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/grass-jit.dst"
# The player's record in this state (CPUE rev 0, JIT, make_states.py's run): found by tapping each direction and
# walking, then checked by every case below. A heap address, so only for states from that same run.
FACING, TILE_X, TILE_Z, COUNTER = 0x022A1A40, 0x022A1A70, 0x022A1A78, 0x022A1B12
UP, DOWN, LEFT, RIGHT = 0, 1, 2, 3


def trace(n: Nds, keys: str) -> list[tuple[int, int, int, int]]:
    """(facing, tile x, tile z, counter) after every frame of `keys`, given as KEY[+KEY]:FRAMES,... (none: no key)."""
    n.load(str(STATE))
    rows = []
    for part in keys.split(","):
        key, frames = part.split(":")
        if key == "none":
            n.hold()
        else:
            n.hold(*key.split("+"))
        for r in n.run(int(frames), trace=[(FACING, 1), (TILE_X, 2), (TILE_Z, 2), (COUNTER, 2)]):
            rows.append((r[0], *struct.unpack_from("<HHH", r, 1)))
    return rows


def changes(rows, field: int) -> list[tuple[int, int]]:
    """(frame, new value) wherever `field` of a row differs from the row before."""
    return [(i, rows[i][field]) for i in range(1, len(rows)) if rows[i][field] != rows[i - 1][field]]


def main() -> int:
    n = Nds(sys.argv[1])
    start = trace(n, "none:2")[-1]
    x0, z0 = start[1], start[2]
    cases = [
        # Holding the facing direction: a walk is decided on the first frame that sees the key and reaches its tile
        # 15 frames later; held on, the next is decided on the frame after: 16 frames a tile.
        ("walk", "right:40", 1, [(16, x0 + 1), (32, x0 + 2)], []),
        # A 1-frame press in the facing direction (lost to the load frame) does nothing; 2 frames walk a tile.
        ("tap facing", "right:2,none:30", 1, [(16, x0 + 1)], []),
        # Another direction: a turn (6 frames from its decision to the next), then the walk if the key is still held.
        ("turn and walk", "left:40", 1, [(22, x0 - 1), (38, x0 - 2)], [(2, LEFT)]),
        ("tap turns", "left:7,none:30", 1, [], [(2, LEFT)]),
        ("hold turns then walks", "left:8,none:30", 1, [(22, x0 - 1)], [(2, LEFT)]),
        # B held: 8 frames a tile.
        ("run", "right+b:40", 1, [(8, x0 + 1), (16, x0 + 2), (24, x0 + 3), (32, x0 + 4)], []),
        # B pressed during a walk: the tile under way is walked, the next is run.
        ("run starts at a tile", "right:20,right+b:30", 1, [(16, x0 + 1), (32, x0 + 2), (40, x0 + 3), (48, x0 + 4)], []),
        # A direction pressed during a walk is not read until the walk's tile is reached.
        ("input waits for the tile", "right:20,left:12,none:20", 1, [(16, x0 + 1), (32, x0 + 2)], []),
        # Pairs of keys: up beats down, down beats left, left beats right.
        ("up+down", "up+down:4", 2, [], [(2, UP)]),
        ("down+left", "down+left:4", 2, [], [(2, DOWN)]),
        ("left+right", "left+right:4", 1, [], [(2, LEFT)]),
    ]
    failed = 0
    for name, keys, axis, tiles, facings in cases:
        rows = trace(n, keys)
        got_tiles = changes(rows, axis)
        got_facings = changes(rows, 0)
        ok = got_tiles == tiles and got_facings == facings
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: tiles {got_tiles} facing {got_facings}"
              + ("" if ok else f", expected tiles {tiles} facing {facings}"), flush=True)
    # Into a blocked tile: up turns and walks two tiles, then bumps. A bump's counter starts at 16 and falls by one
    # every 2 frames; held, the next bump starts 34 frames after the last.
    rows = trace(n, "up:120")
    z = changes(rows, 2)
    bumps = [i for i, v in changes(rows, 3) if v == 16]
    ok = z == [(22, z0 - 1), (38, z0 - 2)] and bumps[:3] == [40, 74, 108]
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} bump: tiles {z} bumps start {bumps[:3]}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
