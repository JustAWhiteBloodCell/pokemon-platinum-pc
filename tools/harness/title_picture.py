#!/usr/bin/env python3
"""Checks the engine's title screen (docs/design/title-screen.md) against the game's top screen. Boots with the fixed
clock and an empty battery, presses A at frame 1,995 to end the opening, and traces the sub engine's DISPCNT each
frame: the title appears on the first frame with BG1-3 on, PRESS START (BG0) must first show FIRST frames later and
then switch BLINK frames later. Then the top screen FIRST + 2 BLINK + 8 frames (shown) and FIRST + 3 BLINK + 8 frames
(hidden) after the title appeared must equal pt_title's pictures for those frames, every pixel at 5 bits a colour.

Prints the timing and the counts; exits 1 on any difference. About 30 s with the JIT.
usage: run.sh tools/harness/title_picture.py ROM SHOWN.ppm HIDDEN.ppm   (pt_title --frame 138 and --frame 170)
"""
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402

FIRST, BLINK = 66, 32
SUB_DISPCNT = 0x04001000
BATTERY = ROOT / ".harness/battery/title_picture"


def layers(n: Nds, frames: int) -> list[int]:
    return [(struct.unpack("<I", r)[0] >> 8) & 0xF for r in n.run(frames, trace=[(SUB_DISPCNT, 4)])]


def differ(n: Nds, ppm) -> int:
    w, h, rgb = ppm
    top = n.screens()[:256 * 192 * 3]
    return sum(any(a >> 3 != b >> 3 for a, b in zip(rgb[3 * i:3 * i + 3], top[3 * i:3 * i + 3])) for i in range(w * h))


def main() -> int:
    rom, shown, hidden = sys.argv[1], read_ppm(sys.argv[2]), read_ppm(sys.argv[3])
    shutil.rmtree(BATTERY, ignore_errors=True)
    n = Nds(rom, battery=BATTERY)
    n.run(1995)
    n.hold("a")
    seen = layers(n, 10)
    n.hold()
    seen += layers(n, 125)
    start = next(i for i, v in enumerate(seen) if v & 0xE == 0xE)
    toggles = [i - start for i in range(start + 1, len(seen)) if (seen[i] ^ seen[i - 1]) & 1]
    print("title at trace frame", start, "PRESS START switches at", toggles)
    good = toggles == [FIRST, FIRST + BLINK]
    n.load_from = None
    nds_frame = len(seen) - start  # frames since the title appeared, now
    failed = not good
    for want, ppm in ((FIRST + 2 * BLINK + 8, shown), (FIRST + 3 * BLINK + 8, hidden)):
        n.run(want - nds_frame, render=8)
        nds_frame = want
        count = differ(n, ppm)
        print(f"frame {want} after the title: {count} pixels differ")
        failed |= count != 0
    n.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
