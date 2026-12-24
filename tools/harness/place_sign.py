"""The sign with a place's name (docs/re/place-sign.md), on the walk from Twinleaf Town over the edge to Route 201: the
frames from the zone's change to each row the sign's lower edge stands at, in and out.

usage: place_sign.py ROM [PICTURE.ppm]   PICTURE: the top screen with the sign all in, for our own beside it"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

EDGE_Z = 863  # Route 201's first row
W, H = 256, 192
COLUMN, ROWS = 40, 45  # looked at: a column under the sign's straight lower edge
HELD, FRAMES, ALL_IN = 48, 200, 100
IN = [(6, 3), (8, 7), (10, 11), (12, 15), (14, 19), (16, 23), (18, 27), (20, 31), (22, 35), (24, 37)]
OUT = [(146, 33), (148, 29), (150, 25), (152, 21), (154, 17), (156, 13), (158, 9), (160, 5), (162, 1), (164, None)]


def lower_edge(screen: bytes) -> int | None:
    """The last row of the sign's black shadow."""
    def black(y):
        return screen[(y * W + COLUMN) * 3:(y * W + COLUMN) * 3 + 3] == b"\0\0\0"
    rows = [y for y in range(1, ROWS) if black(y) and not black(y + 1)]
    return max(rows, default=None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(ROOT / ".harness/states/twinleaf-edge.dst"))
    nds.hold("up")
    last, entered, seen = None, None, []
    for f in range(FRAMES):
        if f == HELD:
            nds.hold()
        nds.run(1, render=1)
        if entered is None and nds.u32(sc.PLAYER_RECORD + 0x6C) == EDGE_Z:
            entered = f
        edge = lower_edge(nds.screens())
        if edge != last:
            seen.append((f - (entered or 0), edge))
        last = edge
        if f == ALL_IN and len(sys.argv) > 2:
            Path(sys.argv[2]).write_bytes(b"P6\n%d %d\n255\n" % (W, H) + nds.screens()[:W * H * 3])
    ok = seen == IN + OUT
    print("ok  " if ok else "FAIL", "the sign's lower edge, by frames from the zone's change:", seen)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
