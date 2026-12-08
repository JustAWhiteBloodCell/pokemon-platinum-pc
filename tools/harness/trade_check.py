"""The trade demo's pictures against the game's (docs/design/trade.md, The picture).

Runs trade_swap.py for trades 2 and 0 with PT_TRADE_SHOTS and PT_TRADE_SHOT_FRAMES, which save both screens on the
COMPARED and BALL frames (each file named by the engine's frame), and compares the engine's pictures that
trade_screen_test writes with PT_TRADE_PICTURES into ENGINE_DIR (tN-FFFF.ppm, magenta where clear) with the screen the
game shows them on at that frame (trade.md, The demo: the bottom in phase 0, the top after phase 1's swap and in
phase 6), at 5 bits a colour. Prints the count that differ for each, and fails if any COMPARED frame differs.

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
# Engine A's frames on the top screen (apps::tradeOnTop): the first and the one after the last.
ON_TOP = ((759, 1158), (1201, 1708), (1780, 2825))
CLEAR = b"\xff\x00\xff"
# trade_screen_test's kCompared: the static frames, the fade, the whitening and the burst in phases 0 and 6 (before
# 2257 the game's 3D ball still covers part of the burst), and phases 1 to 5's backdrops.
COMPARED = {2: (254, 360, 368, 372, 380, 548, 560, 576, 590, 760, 1180, 1347, 1355, 1363, 1430, 1436, 1460, 1490,
               1491, 1500, 1550, 1558, 1566, 1720, 1800, 2040, 2060, 2064, 2070, 2080, 2090, 2258, 2262, 2266, 2276,
               2504, 2804), 0: (2504,)}
# trade_screen_test's drawnBall: pictures with the 3D ball (phases 0, 1 and 6, and phase 1's streaks), counted and
# printed, not failed: the ball's edges and some colours differ (design/trade.md, The ball).
BALL = {2: (454, 654, 704, 804, 904, 1104, 1200, 1230, 1290, 1320, 1590, 1640, 1700, 1715, 1840, 1960, 2204)}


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
        balls = BALL.get(trade, ())
        shots = ROOT / ".harness/work/trade_check" / f"t{trade}"
        shots.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, PT_TRADE_SHOTS=str(shots), PT_TRADE_SHOT_FRAMES=",".join(map(str, frames + balls)))
        subprocess.run([sys.executable, "-I", str(HERE / "trade_swap.py"), rom, str(trade)], env=env,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        for frame in frames:
            differ = compare(shots / f"trade{trade}-{frame:04d}.png", engine / f"t{trade}-{frame:04d}.ppm", frame)
            failed += differ != 0
            print(f"{'ok  ' if differ == 0 else 'FAIL'} trade {trade} frame {frame}: {differ} px differ")
        for frame in balls:
            differ = compare(shots / f"trade{trade}-{frame:04d}.png", engine / f"t{trade}-{frame:04d}.ppm", frame)
            print(f"ball trade {trade} frame {frame}: {differ} px differ")
    return 1 if failed else 0


def compare(shot: Path, picture: Path, frame: int) -> int:
    """The pixels of the engine's picture (not clear) that differ from the screen engine A is on at `frame`."""
    game, mine = png(shot), ppm(picture)
    top = 0 if any(first <= frame < end for first, end in ON_TOP) else HEIGHT
    differ = 0
    for i in range(WIDTH * HEIGHT):
        e = mine[3 * i:3 * i + 3]
        g = game[3 * (top * WIDTH + i):3 * (top * WIDTH + i) + 3]
        differ += e != CLEAR and any(x >> 3 != y >> 3 for x, y in zip(e, g))
    return differ


if __name__ == "__main__":
    sys.exit(main())
