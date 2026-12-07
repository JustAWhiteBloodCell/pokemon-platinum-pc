#!/usr/bin/env python3
"""Checks the engine's party screen (docs/design/field-menus.md, Party screen) against the game's background layers.
From a save state on Route 201 with one Pokémon, copied into the next slots up to COUNT (default 1), X then A opens the party screen; 90 frames later the main engine's BG
layers 3, 2, 1 and 0 (the upper screen) are rebuilt from the game's VRAM, screen maps and palette RAM, back to front,
colour 0 clear, without sprites. Every pixel must equal the engine's picture (pt_menu --party COUNT) at 5 bits a colour.

Prints the count and exits 1 if any differs. About 15 s, without the JIT.
usage: run.sh tools/harness/menu_party.py ROM STATE.dst PARTY.ppm [COUNT]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402


PARTY = 0x0227E250  # party entry 0 in RAM (battle_turns.py); the count is the word before it
ENTRY = 236


def rgb(c: int) -> bytes:
    return bytes((c >> s & 31) << 3 for s in (0, 5, 10))


def layers(nds: Nds) -> bytes:
    """The main engine's text BG layers 3 to 0 over colour 0 of palette 0, 4-bit tiles, 256 x 256 maps."""
    disp = nds.u32(0x04000000)
    pal = struct.unpack("<256H", nds.read(0x05000000, 512))
    vram = nds.read(0x06000000, 0x20000)
    img = bytearray(rgb(pal[0]) * (256 * 192))
    for n in (3, 2, 1, 0):
        cnt = nds.u16(0x04000008 + 2 * n)
        screen = ((cnt >> 8) & 31) * 0x800 + ((disp >> 27) & 7) * 0x10000
        chars = ((cnt >> 2) & 15) * 0x4000 + ((disp >> 24) & 7) * 0x10000
        for ty in range(24):
            for tx in range(32):
                e = struct.unpack_from("<H", vram, screen + 2 * (ty * 32 + tx))[0]
                t, fx, fy, p = e & 0x3FF, e >> 10 & 1, e >> 11 & 1, e >> 12
                for y in range(8):
                    for x in range(8):
                        sx, sy = (7 - x if fx else x), (7 - y if fy else y)
                        v = (vram[chars + t * 32 + sy * 4 + sx // 2] >> (4 * (sx & 1))) & 15
                        if v:
                            o = 3 * ((ty * 8 + y) * 256 + tx * 8 + x)
                            img[o:o + 3] = rgb(pal[p * 16 + v])
    return bytes(img)


def main() -> int:
    rom, state, (w, h, ours) = sys.argv[1], sys.argv[2], read_ppm(sys.argv[3])
    nds = Nds(rom, jit=False)
    nds.load(state)
    count = int(sys.argv[4]) if len(sys.argv) > 4 else 1
    for n in range(1, count):
        nds.write(PARTY + ENTRY * n, nds.read(PARTY, ENTRY))
    nds.write(PARTY - 4, bytes([count]))
    nds.run(10)
    for key, after in (("x", 30), ("a", 90)):
        nds.hold(key)
        nds.run(2)
        nds.hold()
        nds.run(after)
    game = layers(nds)
    nds.close()
    differ = [(i // 3 % 256, i // 3 // 256) for i in range(0, w * h * 3, 3)
              if any(a >> 3 != b >> 3 for a, b in zip(ours[i:i + 3], game[i:i + 3]))]
    print(f"party screen, BG layers 3-0: {len(differ)} of {w * h} pixels differ" + (f", first at {differ[0]}" if differ else ""))
    return 1 if differ or (w, h) != (256, 192) else 0


if __name__ == "__main__":
    sys.exit(main())
