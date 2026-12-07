#!/usr/bin/env python3
"""Checks the engine's picture of the mart (docs/design/shop-screen.md, The picture) against the game's. From the house
state of script_commands.py, the test-bed script is rewritten to open list 8 (as script_shop.py), with the money set to
MONEY. Then KEYS (letters: a, b, u for Up, d for Down, r, l, each pressed with 20 frames after; a dot waits 30), and the upper screen
taken 40 frames after the last. Every pixel of the engine's picture (pt_menu --shop ... --money MONEY) that is not
magenta must equal the game's at 5 bits a colour, but for the boxes SKIP=X0,Y0,X1,Y1 (repeatable). DIFF.ppm, if given,
shows the game's screen with differing pixels in magenta; GAME.ppm=PATH writes the game's screen as it is.

Prints the count and exits 1 if any differs. About 20 s, without the JIT.
usage: run.sh tools/harness/shop_picture.py ROM PICTURE.ppm MONEY KEYS [DIFF.ppm] [SKIP=...] [GAME=PATH]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

MONEY = 0x0227E22C
KEYS = {"a": "a", "b": "b", "u": "up", "d": "down", "r": "right", "l": "left"}


def main() -> int:
    rom, (w, h, rgb), money, keys = sys.argv[1], read_ppm(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    rest = sys.argv[5:]
    diff = next((a for a in rest if "=" not in a), None)
    skips = [tuple(int(v) for v in a[5:].split(",")) for a in rest if a.startswith("SKIP=")]
    game = next((a[5:] for a in rest if a.startswith("GAME=")), None)
    nds = Nds(rom, jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)

    def on73(addr, size):
        nds.write(MONEY, struct.pack("<I", money))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(328, 8) + words(76, 25, 0, 2))

    handler = sc.handler(nds, 73)
    nds.hook("exec", handler, on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(120)
    nds.hook("exec", handler, None)
    for k in keys:
        if k == ".":
            nds.run(30)
            continue
        nds.hold(KEYS[k])
        nds.run(2)
        nds.hold()
        nds.run(20)
    nds.run(40, render=1)
    top = bytearray(nds.screens()[:256 * 192 * 3])
    if game:
        Path(game).write_bytes(b"P6\n256 192\n255\n" + bytes(top))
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
    print(f"shop screen: {differ} of {shown} pixels differ")
    if diff:
        Path(diff).write_bytes(b"P6\n256 192\n255\n" + bytes(top))
    nds.close()
    return 1 if differ or not shown else 0


if __name__ == "__main__":
    sys.exit(main())
