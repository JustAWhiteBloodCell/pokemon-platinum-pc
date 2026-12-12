#!/usr/bin/env python3
"""Checks the engine's field menu (docs/design/field-menus.md, Field menu) against the game's. From a save state on
Route 201 with one Pokémon, X is pressed for 2 frames, then Down CURSOR times (default 0), each held 2 frames and 20
apart. The top screen is taken FRAMES (default 40, at least SHOWN_FROM) frames into the chosen icon's animation: the
screen of frame FRAMES + OPEN_AT after X's first frame shows its frame FRAMES, or FRAMES + MOVED_AT after the last
Down's (field-menus.md, Field menu; before SHOWN_FROM the game shows no menu, or the cursor where it was: with CURSOR
2 or more, FRAMES under SHOWN_FROM is allowed, for a PPM of row CURSOR - 1 at frame FRAMES + APART + PRESS). Every
pixel the engine's picture covers (pt_menu --field CURSOR,FRAMES, magenta where clear), placed at (152, 0), must
equal the game's at 5 bits a colour: the window, the words, the icons, the chosen one turned and grown, and the
highlight of the cursor's row. With PT_GIRL=1 the profile's gender byte is set to the girl before X
(pt_menu --field-girl 1).

Prints the count and exits 1 if any differs. About 15 s, without the JIT.
usage: run.sh tools/harness/menu_field.py ROM STATE.dst FIELD.ppm [CURSOR [FRAMES]]
"""
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402

AT_X, AT_Y = 152, 0
GENDER = 0x0227E1B0 + 0x80  # the profile's gender byte (character_looks.py); PT_GIRL=1 sets it before X
PRESS, APART, OPEN_AT, MOVED_AT, SHOWN_FROM = 2, 20, 6, 2, 2


def main() -> int:
    rom, state, ppm = sys.argv[1], sys.argv[2], read_ppm(sys.argv[3])
    nds = Nds(rom, jit=False)
    nds.load(state)
    nds.run(10)
    if os.environ.get("PT_GIRL") == "1":
        nds.write(GENDER, bytes([1]))
    cursor = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    frames = int(sys.argv[5]) if len(sys.argv) > 5 else 40
    nds.hold("x")
    nds.run(PRESS)
    nds.hold()
    at = OPEN_AT
    for _ in range(cursor):
        nds.run(APART)
        nds.hold("down")
        nds.run(PRESS)
        nds.hold()
        at = MOVED_AT
    if frames < SHOWN_FROM and cursor < 2:
        print(f"field menu: FRAMES {frames} is before the game shows it")
        return 1
    nds.run(frames + at - PRESS + 1, render=1)
    top = nds.screens()[:256 * 192 * 3]
    w, h, rgb = ppm
    shown = differ = 0
    pairs = {}
    for y in range(h):
        for x in range(w):
            ours = rgb[3 * (y * w + x):3 * (y * w + x) + 3]
            if ours == b"\xff\x00\xff":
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
