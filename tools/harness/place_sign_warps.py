"""Which warps bring the sign with a place's name (docs/re/place-sign.md): out of a house into its own town, into the
house, between two caves of one place, and out of the cave (into it the dark hides the sign's edge). For each, the
frames from the zone's change to each row the sign's lower edge stands at, and to each change of the top screen's
brightness.

usage: place_sign_warps.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from field_side_walls import warp  # noqa: E402
from nds import Nds  # noqa: E402
from place_sign import H, W, lower_edge  # noqa: E402

ZONE, BRIGHT = 0x0227F430, 0x0400006C
HELD, FRAMES = 20, 520
ALL_IN = 37  # the row the lower edge comes to rest at
# The zone, the tile, the way faced and the key; whether a sign comes.
CASES = [("a house to its town", 4, 3, 11, 1, "down", True), ("into the house", 3, 180, 756, 0, "up", False),
         ("cave to cave", 199, 15, 2, 0, "up", True), ("out of a cave", 198, 11, 2, 0, "up", True)]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    bad = 0
    for name, zone, x, z, facing, key, comes in CASES:
        warp(nds, zone, x, z, facing)
        changed, edge, bright, edges, brights = None, None, None, [], []
        nds.hold(key)
        for frame in range(FRAMES):
            if frame == HELD:
                nds.hold()
            nds.run(1, render=1)
            if changed is None:
                if nds.u32(ZONE) == zone:
                    continue
                changed = frame
            now = lower_edge(nds.screens()[:W * H * 3]), nds.u16(BRIGHT)
            if now[0] != edge:
                edges.append((frame - changed, now[0]))
            if now[1] != bright:
                brights.append((frame - changed, hex(now[1])))
            edge, bright = now
        rested = [f for f, row in edges if row == ALL_IN]
        came = len(rested) > 0
        bad += changed is None or came != comes
        print("ok  " if came == comes else "FAIL", name, edges, "bright", brights, flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
