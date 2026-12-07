#!/usr/bin/env python3
"""Checks the engine's field menu (docs/design/field-menus.md, Field menu) against the game's. From a save state on
Route 201 with one Pokémon, X is pressed, and the top screen taken 40 frames later, with the cursor on the first row.
Every pixel the engine's picture covers (pt_menu --field 0, magenta where clear), placed at (152, 0), must equal the
game's at 5 bits a colour, but for the icons' column (the window's x below 28) and the cursor's row and a pixel above
and below it, where the game draws its highlight: both are sprites, not drawn by the engine.

Prints the count and exits 1 if any differs. About 15 s, without the JIT.
usage: run.sh tools/harness/menu_field.py ROM STATE.dst FIELD.ppm
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402

AT_X, AT_Y = 152, 0
WINDOW = 8  # the frame's width: the window starts 8 pixels into the picture
ICONS, ROW = 28, 24


def main() -> int:
    rom, state, ppm = sys.argv[1], sys.argv[2], read_ppm(sys.argv[3])
    nds = Nds(rom, jit=False)
    nds.load(state)
    nds.run(10)
    nds.hold("x")
    nds.run(2)
    nds.hold()
    nds.run(40, render=4)
    top = nds.screens()[:256 * 192 * 3]
    w, h, rgb = ppm
    shown = differ = 0
    pairs = {}
    for y in range(h):
        for x in range(w):
            ours = rgb[3 * (y * w + x):3 * (y * w + x) + 3]
            wx, wy = x - WINDOW, y - WINDOW
            if ours == b"\xff\x00\xff" or (0 <= wx < ICONS and 0 <= wy) or -1 <= wy <= ROW:
                continue
            o = 3 * ((AT_Y + y) * 256 + AT_X + x)
            shown += 1
            if any(a >> 3 != b >> 3 for a, b in zip(ours, top[o:o + 3])):
                differ += 1
                pairs.setdefault((ours.hex(), top[o:o + 3].hex()), []).append((x, y))
    print(f"field menu: {differ} of {shown} pixels differ")
    for (ours, game), where in sorted(pairs.items(), key=lambda p: -len(p[1]))[:6]:
        print(f"  ours {ours}, the game's {game}: {len(where)} pixels, first at {where[0]}")
    nds.close()
    return 1 if differ or not shown else 0


if __name__ == "__main__":
    sys.exit(main())
