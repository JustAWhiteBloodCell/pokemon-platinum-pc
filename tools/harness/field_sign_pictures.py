"""Town and arrow signs read in play (script-commands/000-099.md, Signboards): command 54 is given picture 0, and the
board shows the picture of the sign's own event (its half word at byte 14). Each sign is stepped up to; the board
(given to the routine at 0x021E1B40) must hold that number at + 0x10. The slide: on each frame, how far under its
place the board stands on the screen, as it opens and, after A, as it closes; it must go by SLIDE. About 1 min.
usage: run.sh field_sign_pictures.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from field_side_walls import warp  # noqa: E402
from nds import Nds  # noqa: E402
from person_heights import zone_events  # noqa: E402
from ndsfs import Rom  # noqa: E402

UP, BOARD_REQUEST, PICTURE, STYLE = 0, 0x021E1B40, 0x10, 0x12
OWN_PICTURE = 14  # in a person's event
SIGNS = ((45, 260, 747), (342, 109, 856), (3, 176, 744), (33, 54, 754), (172, 849, 580))
SLIDE = [32, 16, 0, 16, 32, None]  # up as it opens, down as it closes, then under the screen's edge
WATCH, SHUT, TOP, ROW = 90, 40, 144, 256 * 3
SHIFTS, PART = range(0, 40), slice(20 * 3, 60 * 3)  # columns of the sign's picture, which hide the field
CLEAR, FULL = 2, 46  # the board's rows that hide it: past its clear top and bottom ones


def main() -> int:
    rom, bad = Rom(Path(sys.argv[1]).read_bytes()), 0
    nds = Nds(sys.argv[1], jit=False)
    for zone, x, z in SIGNS:
        event = next(p for p in zone_events(rom, zone)["people"] if struct.unpack_from("<HH", p, 24) == (x, z))
        own, = struct.unpack_from("<H", event, OWN_PICTURE)
        warp(nds, zone, x, z + 2, UP)
        boards: list[int] = []
        nds.hook("exec", BOARD_REQUEST, lambda _a, _n, boards=boards: boards.append(nds.register("r0")))
        frames, asked = [], []
        for k in range(WATCH + SHUT):
            nds.hold(*(["up"] if k < 4 else ["a"] if WATCH <= k < WATCH + 4 else []))
            nds.run(1, render=1)
            screen = nds.screens()
            frames.append([screen[ROW * y:ROW * (y + 1)][PART] for y in range(TOP, 192)])
            asked.append(len(boards))
        nds.hold()
        nds.hook("exec", BOARD_REQUEST, None)
        last = frames[WATCH - 1]
        # How far down the board stands: its rows are the last place's, moved.
        down = [next((s for s in SHIFTS if f[s + CLEAR:s + FULL] == last[CLEAR:min(FULL, len(last) - s)]), None)
                for f in frames]
        has, style = (nds.u16(boards[0] + PICTURE), nds.read(boards[0] + STYLE, 1)[0]) if boards else (None, None)
        slid = [down[k] for k in range(1, len(down)) if down[k] != down[k - 1]]
        good = has == own and slid == SLIDE
        bad += not good
        print("ok  " if good else "FAIL",
              f"zone {zone} sign at {(x, z)}: its picture {own}, the board's {has}, style {style}")
        requests = [k for k in range(1, len(asked)) if asked[k] != asked[k - 1]]
        moves = [(k, down[k]) for k in range(1, len(down)) if down[k] != down[k - 1]]
        print("     requests on frames", requests, "the board's place (frame, dots under)", moves, flush=True)
    print("ENDED,", bad, "wrong")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
