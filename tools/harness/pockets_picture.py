#!/usr/bin/env python3
"""Checks the engine's picture of the bag's screen (docs/design/pocket-screen.md, The picture) against the game's. From
a save state on Route 201, COUNT slots of the Items pocket get items 17 on with counts 1, 10, 19, ... (as
pockets_list.py); X, Down and A open the bag; Down is pressed DOWNS times, and the upper screen taken 30 frames after.
Every pixel of the engine's picture (pt_menu --bag 0,S,R --items COUNT, for the place those Downs reach) that is not
magenta must equal the game's at 5 bits a colour, but for the boxes SKIP=X0,Y0,X1,Y1 (repeatable), where the game draws
sprites the engine does not draw yet. DIFF.ppm, if given, shows the game's screen with differing pixels in magenta.

Prints the count and exits 1 if any differs. About 20 s, without the JIT.
usage: run.sh tools/harness/pockets_picture.py ROM STATE.dst PICTURE.ppm COUNT DOWNS [DIFF.ppm] [SKIP=...]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402

ITEMS = 0x0227E7E0


def main() -> int:
    rom, state, ppm, count, downs = sys.argv[1], sys.argv[2], read_ppm(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
    diff = next((a for a in sys.argv[6:] if not a.startswith("SKIP=")), None)
    skips = [tuple(int(v) for v in a[5:].split(",")) for a in sys.argv[6:] if a.startswith("SKIP=")]
    nds = Nds(rom, jit=False)
    nds.load(state)
    nds.write(ITEMS, b"".join(struct.pack("<HH", 17 + i, 1 + 9 * i) for i in range(count)))
    nds.run(10)

    def tap(key: str, wait: int = 12) -> None:
        nds.hold(key)
        nds.run(2)
        nds.hold()
        nds.run(wait)

    tap("x", 30)
    tap("down")
    tap("a", 90)
    for _ in range(downs):
        tap("down")
    nds.run(30, render=1)
    top = bytearray(nds.screens()[:256 * 192 * 3])
    w, h, rgb = ppm
    shown = differ = 0
    for y in range(h):
        for x in range(w):
            ours = rgb[3 * (y * w + x):3 * (y * w + x) + 3]
            if ours == b"\xff\x00\xff" or any(x0 <= x < x1 and y0 <= y < y1 for x0, y0, x1, y1 in skips):
                continue
            o = 3 * (y * 256 + x)
            shown += 1
            if any(a >> 3 != b >> 3 for a, b in zip(ours, top[o:o + 3])):
                differ += 1
                top[o:o + 3] = b"\xff\x00\xff"
    print(f"bag screen: {differ} of {shown} pixels differ")
    if diff:
        Path(diff).write_bytes(b"P6\n256 192\n255\n" + bytes(top))
    nds.close()
    return 1 if differ or not shown else 0


if __name__ == "__main__":
    sys.exit(main())
