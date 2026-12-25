"""How high the player stands after a warp (190) to a tile with no ground in the Distortion World's maps
(docs/re/distortion-world.md, Coordinates). By distortion_floors.py's way in: a warp to 579 and from there to the
place. The places tell two rules apart, "one tile over the zone's origin" and "the height of the floating floor there":
two of zone 573's floors stand 12 tiles over its origin and 10 under it, and two places have no floor. Checked: the
player's tile and height at each.
About 5 min. usage: run.sh tools/harness/distortion_arrival.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import distortion_floors as df  # noqa: E402
import distortion_lift as dl  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

FACING_DOWN = 1
STORY = {573: 1, 580: 6}  # 0x4055, so that no scene starts
# Zone, its origin's y, the shared space's x and z, and what is there.
PLACES = ((573, 288, 55, 40, "script file 237's way in"), (573, 288, 40, 53, "beside the lift, 289 high"),
          (573, 288, 37, 49, "a floor 300 high"), (573, 288, 32, 33, "a floor 278 high"),
          (573, 288, 38, 58, "no floor"), (580, 114, 85, 88, "beside the lift, 115 high"),
          (580, 114, 60, 50, "no floor"))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for zone, origin, x, z, what in PLACES:
        df.enter(nds, zone, x, z, FACING_DOWN, STORY[zone])
        got = dl.record(nds)
        df.check(f"{zone} at ({x}, {z}), {what}: a tile over the origin", got == (zone, x, origin + 1, z, origin + 1), got)
    nds.close()
    return 1 if df.FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
