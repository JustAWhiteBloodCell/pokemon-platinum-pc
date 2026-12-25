#!/usr/bin/env python3
"""Checks the player's movement timings in the harness (docs/re/field-movement.md, Timings).

From grass-jit.dst (Route 201, facing right, open ground left, right and down, two free tiles up then a blocked one),
each case holds keys for a number of frames and traces the player's record every frame: facing, tile x and z, the
action counter and the position, and make_states.py's tile words. It then checks the frames on which they change, and
their values, against what field-movement.md claims. Frame numbers count from the load. In that state the pad is read
on odd frames only (field-movement.md).

The exit mat cases and the house's pad parity start in the rival's house, standing on its mat just after coming in.
That state is made here the first time, by make_states.py's own steps from newgame-jit.dst, and kept in .harness/work.

Prints one line a case and exits 1 if any differs. About 30 s, the first time 50. usage: run.sh
tools/harness/field_timing.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_states  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/grass-jit.dst"
HOUSE = ROOT / ".harness/work/field-house-jit.dst"
# The tile words make_states.py reads: outdoors they hold the map's global tile, so a warp outside shows in them.
DRAWN_X, DRAWN_Z = 0x021C5CE6, 0x021C5CEE
# The player's record in this state (CPUE rev 0, JIT, make_states.py's run): found by tapping each direction and
# walking, then checked by every case below. A heap address, so only for states from that same run.
FACING, TILE_X, TILE_Z, COUNTER = 0x022A1A40, 0x022A1A70, 0x022A1A78, 0x022A1B12
# The position, 20.12, in the same record: 16 units a tile, so a tile is 16 << 12, and at rest the tile's middle.
POS_X, POS_Z = 0x022A1A88, 0x022A1A90
TILE_UNITS = 16 << 12
UP, DOWN, LEFT, RIGHT = 0, 1, 2, 3


class _Inside(Exception):
    pass


class _Driver(make_states.Driver):
    def expect(self, where, what):
        super().expect(where, what)
        if what == "in the rival's house":
            self.n.save(str(HOUSE))
            raise _Inside()


def make_house(n: Nds) -> None:
    """Saves HOUSE: make_states.py's battle stage from newgame-jit.dst, up to standing inside the rival's house."""
    n.load(str(make_states.STATES / "newgame-jit.dst"))
    try:
        make_states.battle(_Driver(n))
    except _Inside:
        return
    raise RuntimeError("the rival's house was not reached")


def trace(n: Nds, keys: str, state: Path = STATE) -> list[tuple[int, ...]]:
    """(facing, tile x, tile z, counter, position x, position z, tile word x, tile word z) after every frame of `keys`,
    given as KEY[+KEY]:FRAMES,... (none: no key)."""
    n.load(str(state))
    rows = []
    for part in keys.split(","):
        key, frames = part.split(":")
        if key == "none":
            n.hold()
        else:
            n.hold(*key.split("+"))
        fields = [(FACING, 1), (TILE_X, 2), (TILE_Z, 2), (COUNTER, 2), (POS_X, 4), (POS_Z, 4), (DRAWN_X, 2),
                  (DRAWN_Z, 2)]
        for r in n.run(int(frames), trace=fields):
            rows.append((r[0], *struct.unpack_from("<HHHiiHH", r, 1)))
    return rows


def changes(rows, field: int) -> list[tuple[int, int]]:
    """(frame, new value) wherever `field` of a row differs from the row before."""
    return [(i, rows[i][field]) for i in range(1, len(rows)) if rows[i][field] != rows[i - 1][field]]


def drawn(n: Nds, keys: str) -> list[tuple[int, int]]:
    """make_states.py's tile words after every frame of `keys`, from HOUSE."""
    n.load(str(HOUSE))
    rows = []
    for part in keys.split(","):
        key, frames = part.split(":")
        if key == "none":
            n.hold()
        else:
            n.hold(*key.split("+"))
        rows += [struct.unpack_from("<HH", r) for r in n.run(int(frames), trace=[(DRAWN_X, 2), (DRAWN_Z, 2)])]
    return rows


def main() -> int:
    # A battery folder of its own, empty at first, as make_states.py uses.
    n = Nds(sys.argv[1], battery=ROOT / ".harness/battery/field_timing")
    if not HOUSE.exists():
        make_house(n)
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
        # The pad is read every other frame: here the odd ones. A 1-frame press on an even frame does nothing.
        ("odd frame read", "none:5,left:1,none:20", 1, [], [(6, LEFT)]),
        ("even frame not read", "none:6,left:1,none:20", 1, [], []),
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

    # The position words: at rest, the middle of the record's tile.
    middle = TILE_UNITS // 2
    ok = start[4:6] == (x0 * TILE_UNITS + middle, z0 * TILE_UNITS + middle)
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} position at rest: {start[4]:#x}, {start[5]:#x} on tile {x0}, {z0}", flush=True)
    # One tile of a held walk, decided on frame 2: the position moves 1/8 tile every 2 frames to the next tile's middle;
    # make_states.py's tile words change halfway, on frame 9, 7 frames before the record's tile. A run: 1/4 tile every 2
    # frames, its tile words on frame 5, 3 frames before the tile. Each stops before the next motion's first move.
    for name, keys, steps, word in [("walk", "right:17", 8, 9), ("run", "right+b:9", 4, 5)]:
        rows = trace(n, keys)
        step = TILE_UNITS // steps
        moves = [(2 + 2 * k, start[4] + (k + 1) * step) for k in range(steps)]
        got_moves, got_word = changes(rows, 4), changes(rows, 6)
        ok = got_moves == moves and got_word == [(word, x0 + 1)]
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name} drawn: position {[(i, hex(v)) for i, v in got_moves]}"
              f" tile words {got_word}" + ("" if ok else f", expected {[(i, hex(v)) for i, v in moves]}"
                                           f" and {[(word, x0 + 1)]}"), flush=True)
    # The counter's first value, set on the frame of the decision: 7 for a walk, 2 for a turn.
    for name, keys, expected in [("walk", "right:2,none:30", (2, 7)), ("turn", "left:2,none:30", (2, 2))]:
        first = changes(trace(n, keys), 3)[0]
        ok = first == expected
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name} counter: first {first}" + ("" if ok else f", expected {expected}"),
              flush=True)

    # The rival's house, facing up with open ground ahead: there the pad is read on even frames. A 1-frame press of up
    # on frame 4 walks a tile (reached on frame 18); on frame 5 it does nothing.
    hz0 = trace(n, "none:2", HOUSE)[-1][2]
    for name, keys, tiles in [("house even frame read", "none:4,up:1,none:24", [(18, hz0 - 1)]),
                              ("house odd frame not read", "none:5,up:1,none:24", [])]:
        got = changes(trace(n, keys, HOUSE), 2)
        ok = got == tiles
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: tiles {got}" + ("" if ok else f", expected {tiles}"), flush=True)

    # The exit mat at (6, 10): walking off it and back on does not warp; walking down off it (a turn first, facing up
    # as the player comes in) takes its warp outside, to the house's door at (105, 875).
    side = drawn(n, "none:4,left:40,none:20,right:40,none:40")
    ok = side[-1] == (6, 10) and all(t[1] == 10 for t in side)
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} mat: on and off it, ends at {side[-1]}", flush=True)
    out = drawn(n, "none:4,down:40,none:80")
    ok = (105, 875) in out
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} mat: down off it reaches {out[-1]}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
