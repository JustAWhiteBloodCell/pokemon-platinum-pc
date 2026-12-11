#!/usr/bin/env python3
"""The walkways' blocked tiles in zone 154 (field-movement.md, Walkways; script-commands/300-399.md, Commands 373 and
374). From
the house state of script_commands.py, the test-bed script after 73 is rewritten as script_walkways.py does, to a warp
(190) onto tile (3, 8), the room's first prop, then for rotations 3, 1 and 0 a `374 T` (0, 1 and 2), then a cry. 373
gives rotation 2. After the cry, a direction is held for STEP frames and released
for STEP: the player's tile then. Expected from overlay 8's tables (the explainer named them): a tile of a rectangle
that the rotation lists is blocked. Prints, by rotation and direction, the tile reached and whether it matches.
With SHOTS, a folder, instead the upper screen at each rotation as walkways-R.png. About 3 min.
usage: run.sh field_walkways.py ROM [SHOTS]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from field_water import where  # noqa: E402
from nds import ROOT, Nds, write_png  # noqa: E402
from script_commands import words  # noqa: E402

ZONE, START = 154, (3, 8)
TURN, CRY = 374, 76
STEP, SCRIPT_FRAMES = 16, 400
# rotation: the 374 turn after 373's rotation 2, if any
SETUPS = {0: 2, 1: 1, 2: None, 3: 0}
DIRECTIONS = {"left": (-1, 0), "right": (1, 0), "up": (0, -1), "down": (0, 1)}
# Room 0's rectangles (x0, z0, width, depth) the rotation lists, from overlay 8 (0x0224C8A4 and 0x0224E744).
BLOCKED = {0: [(3, 6, 1, 2), (4, 8, 2, 1), (6, 8, 2, 1), (8, 6, 1, 2), (14, 8, 2, 1), (13, 9, 1, 2)],
           1: [(1, 8, 2, 1), (3, 6, 1, 2), (8, 6, 1, 2), (9, 8, 2, 1), (13, 6, 1, 2), (14, 8, 2, 1)],
           2: [(1, 8, 2, 1), (3, 9, 1, 2), (9, 8, 2, 1), (8, 9, 1, 2), (11, 8, 2, 1), (13, 6, 1, 2)],
           3: [(4, 8, 2, 1), (3, 9, 1, 2), (6, 8, 2, 1), (8, 9, 1, 2), (11, 8, 2, 1), (13, 9, 1, 2)]}


def blocked(rotation: int, x: int, z: int) -> bool:
    return any(x0 <= x < x0 + w and z0 <= z < z0 + d for x0, z0, w, d in BLOCKED[rotation])


def stepped(nds: Nds, rotation: int, key: str) -> tuple:
    turn = SETUPS[rotation]
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, cried = [], []

    def on73(addr, size):
        if not done:
            done.append(1)
            after = b"" if turn is None else struct.pack("<HB", TURN, turn)
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      words(190, ZONE, 0, START[0], START[1], 1) + after + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: cried.append(1)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(SCRIPT_FRAMES):
        if f == 4:
            nds.hold()
        nds.run(1)
        if cried:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    nds.run(STEP)
    before = where(nds)[:2]
    nds.hold(key)
    nds.run(STEP)
    nds.hold()
    nds.run(STEP)
    return before, where(nds)[:2]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    if len(sys.argv) > 2:
        for rotation in SETUPS:
            stepped(nds, rotation, "b")
            nds.run(2, render=2)
            write_png(Path(sys.argv[2]) / f"walkways-{rotation}.png", 256, 192, bytes(nds.screens()[:256 * 192 * 3]))
        return 0
    failed = 0
    for rotation in SETUPS:
        for key, (dx, dz) in DIRECTIONS.items():
            before, after = stepped(nds, rotation, key)
            target = (START[0] + dx, START[1] + dz)
            moved = after == target
            ok = before == START and moved != blocked(rotation, *target)
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} rotation {rotation} {key}: from {before} to {after}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
