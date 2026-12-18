"""Walk-off exits (field-movement.md, Warps): a warp on behaviour 0x62, 0x6C (right), 0x63, 0x6D (left) or 0x6F (down)
is taken by pressing that direction while on its tile, not by stepping onto it. From the house state of
script_commands.py as in field_signs.py: the test-bed script after 73 is rewritten to a warp (190) beside the exit,
facing it, and 2. The direction is pressed for a step onto the tile (`STEP` frames, then released), then pressed again.
Checked: after the first press the zone (0x0227F430) is the same and the player is on the exit; after the second it
has changed.
About 30 s. usage: run.sh field_exits.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ZONE = 0x0227F430  # the zone the player is in
TILE_X, TILE_Z = 0x58, 0x60  # the player's record: its tile
UP, DOWN, LEFT, RIGHT = 0, 1, 2, 3
READY, STEP, SETTLE, PRESS = 300, 6, 60, 60


def walk_off(nds: Nds, zone: int, x: int, z: int, facing: int, key: str) -> tuple:
    """The zone and tile after one step onto the exit, and the zone after a second press."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    rewritten = []

    def on73(addr, size):
        if not rewritten:
            rewritten.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, x, z, facing) + words(2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(READY)
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hold(key)
    nds.run(STEP)
    nds.hold()
    nds.run(SETTLE)
    on = (nds.u32(ZONE), nds.u32(sc.PLAYER_RECORD + TILE_X), nds.u32(sc.PLAYER_RECORD + TILE_Z))
    nds.hold(key)
    nds.run(PRESS)
    nds.hold()
    nds.run(SETTLE)
    return on, nds.u32(ZONE)


# (name, zone, the stand tile beside the exit, facing, key, the exit's tile)
CASES = [
    ("0x62 right", 109, 9, 7, RIGHT, "right", (10, 7)),
    ("0x63 left", 109, 2, 7, LEFT, "left", (1, 7)),
    ("0x6C right", 33, 62, 754, RIGHT, "right", (63, 754)),
    ("0x6D left", 3, 129, 758, LEFT, "left", (128, 758)),
    ("0x6F down", 45, 300, 794, DOWN, "down", (300, 795)),
]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for name, zone, x, z, facing, key, exit_tile in CASES:
        on, after = walk_off(nds, zone, x, z, facing, key)
        ok = on == (zone, *exit_tile) and after != zone
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: after the step {on}, after the press zone {after}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
