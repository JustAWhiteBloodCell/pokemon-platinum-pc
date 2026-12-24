"""The arrow that waits beside the message box while a page follows (docs/design/play.md, Talking), on the rival's
mother's first two waits as message_pages.py reaches them: which of its pictures stands on the screen at each frame, and
where its tiles come from.

usage: message_arrow.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import message_frame as mf  # noqa: E402
import message_pages as mp  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

FRAMES, TILE = 260, 32
LEFT = 3
ARROW, ARROW_TILES, MEMBER = mf.FRAME_BASE + 18, 12, 22
UNDER = mf.FRAME_BASE + 10  # the frame's tiles it stands over
CORNER = (mf.X + mf.W + 1, mf.Y + 2)  # its top left cell


def over(tiles: bytes, under: bytes) -> bytes:
    """The arrow's tiles, their picture moved LEFT pixels, over the frame's two, seen where the arrow has color 0."""
    def pixel(data, tile, x, y):
        return data[tile * TILE + y * 4 + x // 2] >> 4 * (x & 1) & 15
    out = bytearray(ARROW_TILES * TILE)
    for picture in range(ARROW_TILES // 2):  # a row of two tiles
        for y in range(8):
            for x in range(16):
                source = x + LEFT
                color = pixel(tiles, 2 * picture + source // 8, source % 8, y) if source < 16 else 0
                color = color or pixel(under, x // 8, x % 8, y)
                out[(2 * picture + x // 8) * TILE + y * 4 + x % 8 // 2] |= color << 4 * (x & 1)
    return bytes(out)


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    frames = Narc(rom.file({p: i for i, p in rom.names.items()}["graphic/pl_winframe.narc"]))
    nds = mp.below_rivals_mother(sys.argv[1])
    dispcnt = nds.u32(0x04000000)
    nds.press("a")
    bad = 0
    for wait in range(2):
        bg3 = nds.u16(0x0400000E)
        screen = 0x06000000 + (bg3 >> 8 & 31) * 0x800 + (dispcnt >> 27 & 7) * 0x10000
        chars = 0x06000000 + (bg3 >> 2 & 15) * 0x4000 + (dispcnt >> 24 & 7) * 0x10000
        last, seen, text = None, [], []
        before = None
        for frame in range(FRAMES):
            nds.run(1, render=1)
            entry = nds.u16(screen + 2 * (32 * CORNER[1] + CORNER[0])) & 0x3FF
            if entry != last:
                seen.append((frame, entry - mf.FRAME_BASE))
            last = entry
            top = nds.screens()[:mp.WIDTH * 192 * 3]
            body = b"".join(top[(y * mp.WIDTH + 10) * 3:(y * mp.WIDTH + 220) * 3] for y in range(154, 182))
            if body != before:
                text.append(frame)
            before = body
        print("wait", wait, "tiles", seen, "last change of text", text[-3:], flush=True)
        vram = nds.read(chars + ARROW * TILE, ARROW_TILES * TILE)
        file = mf.g2d_data(mf.member(frames, MEMBER), b"RAHC") or b""
        under = nds.read(chars + UNDER * TILE, 2 * TILE)
        bad += vram != over(file, under)
        print("ok  " if vram == over(file, under) else "FAIL", "the file's tiles over the frame's", flush=True)
        nds.press("a")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
