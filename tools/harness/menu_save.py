#!/usr/bin/env python3
"""Checks the engine's save prompt window (docs/design/field-menus.md, Save) against the game's. From a save state on
Route 201 with one Pokémon and no Pokédex, X, Down three times (SAVE) and A are pressed, 22 frames apart, and the top
screen taken 120 frames after. Every pixel of the engine's picture (pt_menu --save-info 342,BADGES,HOURS,MINUTES, at
(0, 0), magenta where clear) must equal the game's at 5 bits a colour. With grass-jit.dst: 0 badges, 0:13.

Prints the count and exits 1 if any differs. About 15 s, without the JIT.
usage: run.sh tools/harness/menu_save.py ROM STATE.dst INFO.ppm
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402


def main() -> int:
    rom, state, (w, h, rgb) = sys.argv[1], sys.argv[2], read_ppm(sys.argv[3])
    nds = Nds(rom, jit=False)
    nds.load(state)
    nds.run(10)
    for key in ("x", "down", "down", "down", "a"):
        nds.hold(key)
        nds.run(2)
        nds.hold()
        nds.run(20)
    nds.run(120, render=1)
    top = nds.screens()[:256 * 192 * 3]
    shown = differ = 0
    for y in range(h):
        for x in range(w):
            ours = rgb[3 * (y * w + x):3 * (y * w + x) + 3]
            if ours == b"\xff\x00\xff":
                continue
            o = 3 * (y * 256 + x)
            shown += 1
            differ += any(a >> 3 != b >> 3 for a, b in zip(ours, top[o:o + 3]))
    print(f"save window: {differ} of {shown} pixels differ")
    nds.close()
    return 1 if differ or not shown else 0


if __name__ == "__main__":
    sys.exit(main())
