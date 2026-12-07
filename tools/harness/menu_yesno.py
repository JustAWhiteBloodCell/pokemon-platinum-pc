#!/usr/bin/env python3
"""Checks the engine's YES/NO menu (docs/design/field-menus.md) against the game's. Command 62 is written into the
friend's mother's script right after her 73 (as script_commands.py does), and the top screen is taken 40 frames after
62 starts, then 20 frames after Down. Every pixel the engine's picture covers (pt_menu --yes-no 0 and 1, magenta where
clear), placed at (192, 96), must equal the game's at 5 bits a colour.

Prints one line a picture and exits 1 if any differs. About 20 s, without the JIT.
usage: run.sh tools/harness/menu_yesno.py ROM YES.ppm NO.ppm
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from script_commands import HOUSE, TO_HER, handler, keys, words  # noqa: E402

AT_X, AT_Y = 192, 96


def read_ppm(path):
    data = Path(path).read_bytes()
    head = data.split(b"\n", 3)
    w, h = map(int, head[1].split())
    return w, h, head[3]


def differing(top: bytes, ppm) -> tuple[int, int, dict]:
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
                key = (ours.hex(), top[o:o + 3].hex())
                pairs.setdefault(key, []).append((x, y))
    return shown, differ, pairs


def main() -> int:
    rom, yes, no = sys.argv[1], read_ppm(sys.argv[2]), read_ppm(sys.argv[3])
    nds = Nds(rom, jit=False)
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    seen = {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(62, 0x4080, 2))

    nds.hook("exec", handler(nds, 73), on73)
    nds.hook("exec", handler(nds, 62), lambda a, n: seen.setdefault("62", nds.frame))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    for _ in range(600):
        if "62" in seen:
            break
        nds.run(1)
    if "62" not in seen:
        print("62 did not start")
        return 1
    failed = False
    nds.run(40, render=4)
    for name, ppm, then in (("cursor on YES", yes, "down"), ("cursor on NO", no, None)):
        shown, differ, pairs = differing(nds.screens()[:256 * 192 * 3], ppm)
        print(f"{name}: {differ} of {shown} pixels differ")
        for (ours, game), where in sorted(pairs.items(), key=lambda p: -len(p[1]))[:5]:
            print(f"  ours {ours}, the game's {game}: {len(where)} pixels, first at {where[0]}")
        failed |= differ != 0 or shown == 0
        if then:
            nds.hold(then)
            nds.run(2)
            nds.hold()
            nds.run(20, render=4)
    nds.screenshot(Path(sys.argv[2]).with_suffix(".game.png"))
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
