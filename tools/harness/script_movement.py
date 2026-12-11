#!/usr/bin/env python3
"""Checks movement lists (script commands 94 and 95; docs/re/game-scripts.md) in the rival's house: 94 on the
test-bed person (local id 0) with a list written after the test-bed script's 73, then 95, then a cry (76 25) to see when the script goes
on. Per frame it reads the environment's running-movement count (+0x06) and her record's tile (+0x58, +0x60) and
facing (+0x28).

For each action of the table below, with counts 1 and 2: the count stays 1 from the 94 until frame
94 + count * frames + 2, the tile moves by count * tiles in the direction, and she faces that way (a wait keeps her facing).
Then a two-entry list (12 twice, then 1): the count and the cry 3 frames after it reaches 0.

The table is the engine's (src/script/movement.h), written again here as what the game is checked against.
Prints one line a check, exits 1 if any differs. About 3 minutes. With actions given, only their checks of the table.
usage: run.sh tools/harness/script_movement.py ROM [ACTION...]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

HER, ENV = sc.HER_RECORD, sc.ENVIRONMENT
STEP = {0: (0, -1), 1: (0, 1), 2: (-1, 0), 3: (1, 0)}
# action: (kind, direction, frames a repeat, tiles a repeat)
TABLE = {**{a: ("face", a, 2, 0) for a in range(4)},
         **{a: ("walk", a - 4, 64, 1) for a in range(4, 8)},
         **{a: ("walk", a - 8, 32, 1) for a in range(8, 12)},
         **{a: ("walk", a - 12, 16, 1) for a in range(12, 16)},
         **{a: ("walk", a - 16, 8, 1) for a in range(16, 20)},
         **{a: ("walk", a - 20, 4, 1) for a in range(20, 24)},
         **{a: ("turn", a - 32, 18, 0) for a in range(32, 36)},
         **{a: ("turn", a - 36, 10, 0) for a in range(36, 40)},
         **{a: ("turn", a - 40, 6, 0) for a in range(40, 44)},
         **{a: ("walk", a - 117, 48, 3) for a in range(117, 120)},
         60: ("wait", None, 4, 0), 64: ("wait", None, 32, 0), 67: ("wait", None, 40, 0), 68: ("wait", None, 40, 0),
         70: ("wait", None, 2, 0), 72: ("wait", None, 2, 0), 74: ("wait", None, 2, 0),
         61: ("wait", None, 6, 0), 62: ("wait", None, 10, 0), 63: ("wait", None, 18, 0), 65: ("wait", None, 34, 0),
         66: ("wait", None, 66, 0), 69: ("wait", None, 2, 0), 73: ("wait", None, 2, 0), 75: ("wait", None, 78, 0),
         100: ("wait", None, 20, 0), 101: ("wait", None, 18, 0), 102: ("wait", None, 44, 0), 103: ("wait", None, 78, 0),
         104: ("wait", None, 44, 0), 153: ("wait", None, 84, 0)}


def body(nds: Nds) -> tuple[tuple[int, int], int]:
    """Her tile and facing."""
    x, z = struct.unpack("<ii", nds.read(HER + 0x58, 4) + nds.read(HER + 0x60, 4))
    return (x, z), nds.u32(HER + 0x28)


def moved(nds: Nds, steps: list[tuple[int, int]], frames: int) -> tuple:
    """94 0 (to the list), 95, 76 25 0, 2, then the list. Returns the 94's frame, the first frame the count is back
    to 0, the cry's frame, her tile and facing at the 94, and at the end."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    lst = b"".join(struct.pack("<HH", a, c) for a, c in steps) + struct.pack("<HH", 0xFE, 0)
    frame, at94, cry, before = [0], [None], [None], [None]

    def on73(addr, size):
        at = nds.u32(nds.register("r0") + 8)
        # 94 ends 10 bytes on; then 95 (2), 76 25 0 (6) and 2 (2): the list is 10 bytes after the 94's end.
        nds.write(at + 2, struct.pack("<HHi", 94, 0, 10) + sc.words(95, 76, 25, 0, 2) + lst)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 94): lambda a, n: (at94.__setitem__(0, frame[0]), before.__setitem__(0, body(nds))),
             sc.CRY: lambda a, n: cry[0] is None and cry.__setitem__(0, frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    back = None
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if back is None and at94[0] is not None and f > at94[0] and nds.u8(ENV + 6) == 0:
            back = f
    for a in hooks:
        nds.hook("exec", a, None)
    return at94[0], back, cry[0], before[0], body(nds)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    only = {int(a) for a in sys.argv[2:]}
    for action, (kind, direction, length, tiles) in TABLE.items():
        if only and action not in only:
            continue
        for count in (1, 2):
            start, back, _, before, (tile, facing) = moved(nds, [(action, count)], 40 + count * length + 20)
            dx, dz = STEP[direction] if direction is not None else (0, 0)
            ok = start is not None and back == start + count * length + 2
            if ok:
                (x, z), was = before
                ok = tile == (x + dx * tiles * count, z + dz * tiles * count) and facing == (
                    was if direction is None else direction)
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} action {action} x{count} ({kind}): 94 at {start}, count 0 at {back}, "
                  f"tile {tile}, facing {facing}", flush=True)
    start, back, cry, before, (tile, facing) = moved(nds, [(12, 2), (1, 1)], 120)
    ok = (start is not None and back == start + 2 * 16 + 2 + 2 and cry == back + 3
          and tile == (before[0][0], before[0][1] - 2) and facing == 1)
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} 12 x2 then 1: 94 at {start}, count 0 at {back}, 95 lets the script on at {cry}, "
          f"tile {tile}, facing {facing}", flush=True)
    # The facing lock: after 71 a walk left and a turn up keep her facing; after 72 a walk right faces right.
    for steps, length, moves, faces in (([(71, 1), (14, 1), (32, 1)], 2 + 16 + 18, -1, None),
                                        ([(71, 1), (14, 1), (72, 1), (15, 1)], 2 + 16 + 2 + 16, 0, 3)):
        start, back, _, before, (tile, facing) = moved(nds, steps, 60 + length)
        (x, z), was = before
        ok = (start is not None and back == start + length + 2 and tile == (x + moves, z)
              and facing == (was if faces is None else faces))
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} lock {steps}: 94 at {start}, count 0 at {back}, tile {tile} from {(x, z)}, "
              f"facing {facing} from {was}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
