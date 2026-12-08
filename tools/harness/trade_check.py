"""The trade demo's pictures against the game's (docs/design/trade.md, The picture).

Runs trade_swap.py for trades 2 and 0 with PT_TRADE_SHOTS and PT_TRADE_SHOT_FRAMES, which save both screens on the
COMPARED frames (each file named by the engine's frame), and compares the engine's pictures that trade_screen_test writes with
PT_TRADE_PICTURES into ENGINE_DIR (tN-FFFF.ppm, magenta where clear) with the screen the game shows them on at that
frame (trade.md, The demo: the bottom in phase 0, the top in phase 6), at 5 bits a colour. Prints the count that
differ for each, and fails if any differ.

About 2 minutes. usage: run.sh trade_check.py ROM ENGINE_DIR
"""
import os
import struct
import subprocess
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from nds import ROOT  # noqa: E402

WIDTH, HEIGHT = 256, 192
PHASE6 = 2103      # from this frame engine A is on the top screen
CLEAR = b"\xff\x00\xff"
# trade_screen_test's kCompared: the static frames, the fade, and the whitening and the burst in phases 0 and 6 (before
# 2257 the game's 3D ball still covers part of the burst).
COMPARED = {2: (254, 360, 368, 372, 380, 548, 560, 576, 590, 2258, 2262, 2266, 2276, 2504, 2804), 0: (2504,)}


def png(path: Path) -> bytes:
    """The RGB rows of a PNG that nds.write_png wrote (8-bit RGB, any filter)."""
    data, at, packed = path.read_bytes(), 8, b""
    width = 0
    while at < len(data):
        n = struct.unpack(">I", data[at:at + 4])[0]
        kind, chunk = data[at + 4:at + 8], data[at + 8:at + 8 + n]
        at += 12 + n
        if kind == b"IHDR":
            width = struct.unpack(">I", chunk[:4])[0]
        elif kind == b"IDAT":
            packed += chunk
    raw, stride, out, prior = zlib.decompress(packed), width * 3, bytearray(), bytearray(width * 3)
    for y in range(len(raw) // (stride + 1)):
        kind, row = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a, b, c = row[x - 3] if x >= 3 else 0, prior[x], prior[x - 3] if x >= 3 else 0
            p = a + b - c
            guess = (a if abs(p - a) <= abs(p - b) and abs(p - a) <= abs(p - c) else b if abs(p - b) <= abs(p - c) else c)
            row[x] = (row[x] + (0, a, b, (a + b) // 2, guess)[kind]) & 255
        out += row
        prior = row
    return bytes(out)


def ppm(path: Path) -> bytes:
    return path.read_bytes().split(maxsplit=4)[4]


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    rom, engine = sys.argv[1], Path(sys.argv[2])
    failed = 0
    for trade, frames in COMPARED.items():
        shots = ROOT / ".harness/work/trade_check" / f"t{trade}"
        shots.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, PT_TRADE_SHOTS=str(shots), PT_TRADE_SHOT_FRAMES=",".join(map(str, frames)))
        subprocess.run([sys.executable, "-I", str(HERE / "trade_swap.py"), rom, str(trade)], env=env,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        for frame in frames:
            game = png(shots / f"trade{trade}-{frame:04d}.png")
            top = 0 if frame >= PHASE6 else HEIGHT
            mine = ppm(engine / f"t{trade}-{frame:04d}.ppm")
            differ = 0
            for i in range(WIDTH * HEIGHT):
                e = mine[3 * i:3 * i + 3]
                g = game[3 * (top * WIDTH + i):3 * (top * WIDTH + i) + 3]
                differ += e != CLEAR and any(x >> 3 != y >> 3 for x, y in zip(e, g))
            failed += differ != 0
            print(f"{'ok  ' if differ == 0 else 'FAIL'} trade {trade} frame {frame}: {differ} px differ")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
