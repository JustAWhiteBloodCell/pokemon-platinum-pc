#!/usr/bin/env python3
"""Where 573 finds the prop it moves (script-commands/500-599.md, Command 573), from the house state of
script_commands.py: for each tile tried, the test-bed script after 73 is rewritten to warp (190) there, wait 60 frames
and run 573 and a cry. A tile is a trip when 573 runs and the game's error routine (0x02022974, the explainer's) is not
called within 20 frames. Checked:
- ship: kind 3 in zone 33, the ship (model 0x22) on tile (47, 749). Of x 42-48 by z 746-752 the trips are exactly
  x 44-46 by z 747-751: 1 to 3 tiles west of the ship and up to 2 north or south. About 40 min.
- boat: kind 2 in zone 165, the boat (model 0x21A) on tile (357, 250). The corners of x 353-359 by z 245-248 are trips,
  and one tile past each edge is none. About 5 min.
usage: run.sh tools/harness/script_sail_area.py ROM ship|boat
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_sail as ss  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

# By prop: 573's words, the zone, the tiles tried and those that make a trip.
BOAT_IN = {(353, 245), (359, 245), (353, 248), (359, 248)}
CASES = {
    "ship": (bytes([3, 3]) + words(288, 100, 502), ss.HARBOUR, [(x, z) for z in range(746, 753) for x in range(42, 49)],
             {(x, z) for x in range(44, 47) for z in range(747, 752)}),
    "boat": (bytes([2, 3]) + words(188, 623, 434), 165, sorted(BOAT_IN | {(352, 247), (360, 247), (356, 244), (356, 249)}),
             BOAT_IN),
}
FRAMES, AFTER = 600, 20


def trip(nds: Nds, operands: bytes, zone: int, start: tuple) -> bool | None:
    """True for a trip, False for the error routine, None when 573 did not run."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, got, frame = [], {}, [0]

    def on73(addr, size):
        if not done:
            done.append(1)
            warp = words(190, zone, 0, *start, ss.START_FACING, ss.COUNT, ss.WAIT, 0x8004)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, warp + words(ss.SAIL) + operands
                      + words(ss.CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, ss.SAIL): lambda a, n: got.setdefault("573", frame[0]),
             ss.ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "573" in got and (f - got["573"] > AFTER or "error" in got):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return ("error" not in got) if "573" in got else None


def main() -> int:
    if len(sys.argv) != 3 or sys.argv[2] not in CASES:
        print(__doc__)
        return 2
    operands, zone, tiles, want = CASES[sys.argv[2]]
    nds = Nds(sys.argv[1], jit=False)
    bad = 0
    for tile in tiles:
        got = trip(nds, operands, zone, tile)
        ok = got == (tile in want)
        bad += not ok
        print(f"\n{'ok  ' if ok else 'FAIL'} {tile}: {'573 did not run' if got is None else 'a trip' if got else 'none'}",
              flush=True)
    return bad > 0


if __name__ == "__main__":
    sys.exit(main())
