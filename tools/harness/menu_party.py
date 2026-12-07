#!/usr/bin/env python3
"""Checks the engine's party screen (docs/design/field-menus.md, Party screen) against the game's layers and sprites.
From a save state on Route 201 with one Pokémon, copied into the next slots up to COUNT (default 1), X then A opens the
party screen; after 90 frames and the KEYs (each pressed for 2 frames, then 20), on a frame where the icons show their
first frame, the main engine's BG layers and sprites (the upper screen) are rebuilt from the game's VRAM, screen maps,
OAM and palette RAM, by priority, colour 0 clear. Every pixel must equal the engine's picture
(pt_menu --party COUNT --cursor N) at 5 bits a colour.

Prints the count and exits 1 if any differs. About 20 s, without the JIT.
usage: run.sh tools/harness/menu_party.py ROM STATE.dst PARTY.ppm [COUNT [KEY,KEY...]]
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


SIZES = {(0, 0): (8, 8), (0, 1): (16, 16), (0, 2): (32, 32), (0, 3): (64, 64), (1, 0): (16, 8), (1, 1): (32, 8),
         (1, 2): (32, 16), (1, 3): (64, 32), (2, 0): (8, 16), (2, 1): (8, 32), (2, 2): (16, 32), (2, 3): (32, 64)}


def layers(nds: Nds) -> bytes:
    """The main engine's text BG layers and its sprites over colour 0 of palette 0, by priority: 4-bit tiles, 256 x 256
    maps, sprites with one-dimensional tile mapping and no rotation."""
    disp = nds.u32(0x04000000)
    pal = struct.unpack("<256H", nds.read(0x05000000, 512))
    obj_pal = struct.unpack("<256H", nds.read(0x05000200, 512))
    vram = nds.read(0x06000000, 0x20000)
    obj_vram = nds.read(0x06400000, 0x20000)
    oam = nds.read(0x07000000, 1024)
    img = bytearray(rgb(pal[0]) * (256 * 192))

    def bg(n: int) -> None:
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

    def obj(i: int) -> None:
        a0, a1, a2 = struct.unpack_from("<3H", oam, i * 8)
        assert not a0 & 0x100 and not a0 & 0x2000, "a rotated or 8-bit sprite"
        w, h = SIZES[(a0 >> 14, a1 >> 14)]
        x0, y0 = a1 & 511, a0 & 255
        x0, y0 = x0 - 512 if x0 >= 256 else x0, y0 - 256 if y0 >= 192 else y0
        base = (a2 & 1023) * (32 << ((disp >> 20) & 3))
        fx, fy, p = a1 >> 12 & 1, a1 >> 13 & 1, a2 >> 12
        for y in range(h):
            for x in range(w):
                px, py = x0 + x, y0 + y
                if not (0 <= px < 256 and 0 <= py < 192):
                    continue
                sx, sy = (w - 1 - x if fx else x), (h - 1 - y if fy else y)
                tile = (sy // 8) * (w // 8) + sx // 8
                v = (obj_vram[base + tile * 32 + (sy & 7) * 4 + (sx & 7) // 2] >> (4 * (sx & 1))) & 15
                if v:
                    o = 3 * (py * 256 + px)
                    img[o:o + 3] = rgb(obj_pal[p * 16 + v])

    shown = [i for i in range(128) if (struct.unpack_from("<H", oam, i * 8)[0] >> 8) & 3 != 2]
    for prio in (3, 2, 1, 0):
        for n in (3, 2, 1, 0):
            if disp >> (8 + n) & 1 and nds.u16(0x04000008 + 2 * n) & 3 == prio:
                bg(n)
        if disp >> 12 & 1:
            for i in reversed(shown):
                if struct.unpack_from("<H", oam, i * 8 + 4)[0] >> 10 & 3 == prio:
                    obj(i)
    return bytes(img)


def icon_tile(nds: Nds) -> int:
    """The first icon's tile: the first sprite in an icon's colour rows (3 to 5)."""
    oam = nds.read(0x07000000, 1024)
    for i in range(128):
        a0, a1, a2 = struct.unpack_from("<3H", oam, i * 8)
        if (a0 >> 8) & 3 != 2 and 3 <= a2 >> 12 <= 5:
            return a2 & 1023
    return -1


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
    for key in (sys.argv[5].split(",") if len(sys.argv) > 5 else []):
        nds.hold(key)
        nds.run(2)
        nds.hold()
        nds.run(20)
    # The icons move between two frames; take the game's picture on the first frame of the lower tile, frame 0.
    seen = []
    for _ in range(40):
        seen.append(icon_tile(nds))
        nds.run(1)
    while icon_tile(nds) != min(seen):
        nds.run(1)
    game = layers(nds)
    nds.close()
    differ = [(i // 3 % 256, i // 3 // 256) for i in range(0, w * h * 3, 3)
              if any(a >> 3 != b >> 3 for a, b in zip(ours[i:i + 3], game[i:i + 3]))]
    print(f"party screen, layers and sprites: {len(differ)} of {w * h} pixels differ" + (f", first at {differ[0]}" if differ else ""))
    return 1 if differ or (w, h) != (256, 192) else 0


if __name__ == "__main__":
    sys.exit(main())
