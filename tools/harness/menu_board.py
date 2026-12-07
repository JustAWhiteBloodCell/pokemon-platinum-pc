#!/usr/bin/env python3
"""Checks the engine's signboard (docs/design/field-menus.md, Signboard) against the game's. A board of the style given,
picture 0, is built and opened in the friend's mother's script right after her 73 (54, 56 3 and 57, as
script_commands.py does), and the top screen is taken 60 frames after 57 starts. Every pixel of the engine's picture
(pt_menu --board STYLE,0 with no message), placed at (0, 144), must equal the game's at 5 bits a colour, but for the
text window's inside, where her message is, which is not the engine's: the frame and the picture
are checked, not the window's inside.

Prints one line and exits 1 if any differs. About 20 s, without the JIT.
usage: run.sh tools/harness/menu_board.py ROM STYLE BOARD.ppm
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from menu_yesno import read_ppm  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import HOUSE, TO_HER, handler, keys, sign  # noqa: E402


def main() -> int:
    rom, style, (w, h, rgb) = sys.argv[1], int(sys.argv[2]), read_ppm(sys.argv[3])
    nds = Nds(rom, jit=False)
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    seen = {}
    nds.hook("exec", handler(nds, 73),
             lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, sign(3, style, 3)))
    nds.hook("exec", handler(nds, 57), lambda a, n: seen.setdefault("57", 1))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    for _ in range(900):
        if "57" in seen:
            break
        nds.run(1)
    if "57" not in seen:
        print("57 did not start")
        return 1
    nds.run(60, render=4)
    top = nds.screens()[:256 * 192 * 3]
    nds.screenshot(Path(sys.argv[3]).with_suffix(".game.png"))
    nds.close()
    left = 9 if style < 2 else 2
    shown = differ = 0
    where = []
    for y in range(h):
        for x in range(w):
            if 8 <= y < 40 and left * 8 <= x < 29 * 8:
                continue
            o = 3 * ((144 + y) * 256 + x)
            ours = rgb[3 * (y * w + x):3 * (y * w + x) + 3]
            if ours == b"\xff\x00\xff":
                continue
            shown += 1
            if any(a >> 3 != b >> 3 for a, b in zip(ours, top[o:o + 3])):
                differ += 1
                where.append((x, y, ours.hex(), top[o:o + 3].hex()))
    print(f"style {style}: {differ} of {shown} pixels differ" + (f", first {where[:4]}" if where else ""))
    return 1 if differ or not shown else 0


if __name__ == "__main__":
    sys.exit(main())
