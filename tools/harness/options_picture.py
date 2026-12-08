#!/usr/bin/env python3
"""Opens the options screen in the game (docs/design/options.md) from a save state and checks the engine's picture
against its upper screen.

WORD=W sets the options word (block 0 + 0x64) first. X, DOWNS Downs (default 4) and A open the screen from the field
menu; after 120 frames KEYS=... are pressed in turn (u d l r a b: Up, Down, Left, Right, A, B; . waits), 30 frames apart, and the
upper screen is taken 30 frames after the last. GAME=PATH.ppm keeps it. With PICTURE=PATH.ppm (options_screen_view
with the same word and keys), every pixel must equal the game's at 5 bits a colour; DIFF=PATH.ppm shows the game's
screen with the differing pixels in magenta. Prints the options word at the end and the count; exits 1 if any
differs. About 15 s, without the JIT.
usage: run.sh tools/harness/options_picture.py ROM STATE.dst [OPTION ...]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402

OPTIONS = 0x0227E1B0 + 0x64
KEYS = {"u": "up", "d": "down", "l": "left", "r": "right", "a": "a", "b": "b"}


def main() -> int:
    rom, state = sys.argv[1], sys.argv[2]
    opts = sys.argv[3:]
    value = lambda key: next((a[len(key):] for a in opts if a.startswith(key)), None)  # noqa: E731
    nds = Nds(rom, jit=False)
    nds.load(state)
    nds.run(2)
    if value("WORD="):
        nds.write(OPTIONS, int(value("WORD="), 0).to_bytes(2, "little"))
    nds.press("x", frames=4, release=40)
    for _ in range(int(value("DOWNS=") or 4)):
        nds.press("down", frames=4, release=20)
    nds.press("a", frames=4, release=120)
    for k in value("KEYS=") or "":
        if k == ".":
            nds.run(30)
        else:
            nds.press(KEYS[k], frames=4, release=26)
    nds.run(29)
    nds.run(1, render=1)
    print(f"options word {nds.u16(OPTIONS):#x}")
    top = bytearray(nds.screens()[:256 * 192 * 3])
    if value("GAME="):
        Path(value("GAME=")).write_bytes(b"P6\n256 192\n255\n" + bytes(top))
    if not value("PICTURE="):
        nds.close()
        return 0
    w, h, rgb = read_ppm(value("PICTURE="))
    differ = 0
    for y in range(h):
        for x in range(w):
            o = 3 * (y * 256 + x)
            if any(a >> 3 != b >> 3 for a, b in zip(rgb[3 * (y * w + x):3 * (y * w + x) + 3], top[o:o + 3])):
                differ += 1
                top[o:o + 3] = b"\xff\x00\xff"
    print(f"options screen: {differ} of {w * h} pixels differ")
    if value("DIFF="):
        Path(value("DIFF=")).write_bytes(b"P6\n256 192\n255\n" + bytes(top))
    nds.close()
    return 1 if differ else 0


if __name__ == "__main__":
    sys.exit(main())
