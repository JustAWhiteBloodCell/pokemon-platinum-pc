#!/usr/bin/env python3
"""Checks the field message box's frame, its colours and the page sound (docs/design/play.md, Talking; O35), from the
friend's mother's message as message_pages.py reaches it.

Read from the DS while her first page shows: the main engine's background 3 (DISPCNT 0x04000000, BG3CNT 0x0400000E),
its screen in BG VRAM (0x06000000) and its tiles, and background palettes 10 and 12 (0x05000000). Claims checked:

- The box's rows 18-23 of background 3: frame tiles from 0x3E2 in palette 10 around a window 27 tiles wide and 4 high at
  tile (2, 19): left columns t, t+1 / t+6, t+7 / t+12, t+13; the top and bottom edges t+2 and t+14 across; right columns
  t+3..t+5 / t+9..t+11 / t+15..t+17; no flips; while more pages follow, the page arrow's tiles t+22..t+25 stand at
  columns 30-31, rows 21-22. The window's own tiles are in palette 12.
- The 18 frame tiles in VRAM are the first 18 of a member s + 2 of graphic/pl_winframe.narc, and palette 10 is member
  s + 25's 16 colours, for the same style s.
- Palette 12 holds the 16 colours of graphic/pl_font.narc member 7. The window's paper is its colour 15, the letters colour 1 and their shadow colour 2: the colours of the
  picture where the box shows paper and text.
- Each press that turns a page calls the sound routine (0x02005748) once, with 1500 (0x5DC); the press that closes the
  box does not.

- With ENGINE_BOX, a picture of the box from `pt_play --message 555,0,2 --picture ENGINE_BOX`: the game's box on her
  third page (no name in it) is the same picture in every pixel the engine draws (its magenta is the frame's
  transparent colour 0), at 5 bits a colour, but for the page arrow's 2 x 2 tiles.

Prints one line a claim and exits 1 if any differs. About 15 s, without the JIT.
usage: run.sh tools/harness/message_frame.py ROM [ENGINE_BOX]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import message_pages as mp  # noqa: E402
from ndsfs import Narc, Rom, lz10_member  # noqa: E402

SOUND = 0x02005748
PAGE_SOUND = 0x5DC
FRAME_BASE = 0x3E2
ARROW = FRAME_BASE + 22
X, Y, W, H = 2, 19, 27, 4


def expected_frame():
	"""(column, row) to frame tile offset from FRAME_BASE, as the claim lays it out."""
	out = {}
	for row, (left, edge, right) in ((Y - 1, ((0, 1), 2, (3, 4, 5))), (Y + H, ((12, 13), 14, (15, 16, 17)))):
		out[X - 2, row], out[X - 1, row] = left
		for c in range(X, X + W):
			out[c, row] = edge
		out[X + W, row], out[X + W + 1, row], out[X + W + 2, row] = right
	for row in range(Y, Y + H):
		out[X - 2, row], out[X - 1, row] = 6, 7
		out[X + W, row], out[X + W + 1, row], out[X + W + 2, row] = 9, 10, 11
	return out


def rgb(c):
	"""A 15-bit colour as DeSmuME's pictures show it: each 5 bits shifted up by 3."""
	return tuple((c >> s & 31) << 3 for s in (0, 5, 10))


def member(narc, i):
	m = narc.member(i)
	return lz10_member(m) or m


def g2d_data(b, tag):
	"""The data of a 2D file's first chunk with this tag, after its header (the tiles' 24 bytes, the colours' 16)."""
	o = 16
	while o + 8 <= len(b):
		size = struct.unpack_from("<I", b, o + 4)[0]
		if b[o:o + 4] == tag:
			skip = 24 if tag == b"RAHC" else 16
			return b[o + 8 + skip:o + size]
		o += max(size, 8)
	return None


def read_ppm(path):
	"""(x, y) to (r, g, b) of a binary PPM of 255 levels."""
	data = Path(path).read_bytes()
	fields, at = [], 0
	while len(fields) < 4:
		while data[at:at + 1].isspace():
			at += 1
		end = at
		while not data[end:end + 1].isspace():
			end += 1
		fields.append(data[at:end])
		at = end
	at += 1
	width, height = int(fields[1]), int(fields[2])
	return {(x, y): tuple(data[at + 3 * (y * width + x):at + 3 * (y * width + x) + 3]) for y in range(height) for x in range(width)}


def main() -> int:
	if len(sys.argv) not in (2, 3):
		print(__doc__)
		return 2
	rom = Rom(Path(sys.argv[1]).read_bytes())
	ids = {p: i for i, p in rom.names.items()}
	frames = Narc(rom.file(ids["graphic/pl_winframe.narc"]))
	nds = mp.below_mother(sys.argv[1])
	sounds = []
	nds.hook("exec", SOUND, lambda a, n: sounds.append(nds.register("r0")))
	nds.press("a")
	top = mp.settle(nds)
	failed = False

	def check(ok, line):
		nonlocal failed
		print(f"{line}: {'ok' if ok else 'differs'}", flush=True)
		failed |= not ok

	dispcnt, bg3 = nds.u32(0x04000000), nds.u16(0x0400000E)
	screen = 0x06000000 + (bg3 >> 8 & 31) * 0x800 + (dispcnt >> 27 & 7) * 0x10000
	chars = 0x06000000 + (bg3 >> 2 & 15) * 0x4000 + (dispcnt >> 24 & 7) * 0x10000
	entries = {(c, r): nds.u16(screen + 2 * (32 * r + c)) for r in range(Y - 1, Y + H + 1) for c in range(32)}
	frame = expected_frame()
	# While more pages follow, the arrow's 2 x 2 tiles (0x3F8 on) stand over the right frame at rows 21 and 22.
	arrow = {(30, 21): 0, (31, 21): 1, (30, 22): 2, (31, 22): 3}
	wrong = [(c, r) for (c, r), e in entries.items() if (c, r) in frame
			 and (e & 0x3FF != (ARROW + arrow[c, r] if (c, r) in arrow else FRAME_BASE + frame[c, r]) or e >> 12 != 10
				  or e & 0xC00)]
	window = [e for (c, r), e in entries.items() if X <= c < X + W and Y <= r < Y + H]
	check(not wrong and all(e >> 12 == 12 for e in window),
		  f"frame tiles around the window: {len(frame) - len(wrong)} of {len(frame)} as laid out, window in palette "
		  f"{sorted({e >> 12 for e in window})}")

	vram_tiles = nds.read(chars + FRAME_BASE * 32, 18 * 32)
	palette = lambda n: [nds.u16(0x05000000 + 32 * n + 2 * i) & 0x7FFF for i in range(16)]
	styles = [s for s in range(32) if s + 25 < frames.count
			  and (g2d_data(member(frames, s + 2), b"RAHC") or b"")[:18 * 32] == vram_tiles
			  and [c & 0x7FFF for c in struct.unpack_from("<16H", g2d_data(member(frames, s + 25), b"TTLP") or bytes(32))] == palette(10)]
	check(len(styles) == 1, f"frame tiles and palette 10 from pl_winframe members s + 2 and s + 25: s in {styles}")

	window_colors = palette(12)
	fonts = Narc(rom.file(ids["graphic/pl_font.narc"]))
	font_colors = [c & 0x7FFF for c in struct.unpack_from("<16H", g2d_data(member(fonts, 7), b"TTLP") or bytes(32))]
	check(window_colors == font_colors, "palette 12 is graphic/pl_font.narc member 7's 16 colours")
	shown = {mp.pixel(top, x, y) for y in range(154, 182) for x in range(24, 220)}
	paper, ink, shadow = rgb(window_colors[15]), rgb(window_colors[1]), rgb(window_colors[2])
	check(mp.pixel(top, 128, mp.PAPER) == paper and ink in shown and shadow in shown and shown <= {paper, ink, shadow},
		  f"paper, letters and shadow are palette 12's colours 15, 1 and 2: {paper}, {ink}, {shadow}")

	presses, pages = [], [top]
	for _ in range(8):
		sounds.clear()
		nds.press("a")
		top = mp.settle(nds)
		presses.append((mp.boxed(top), list(sounds)))
		pages.append(top)
		if not mp.boxed(top):
			break
	if len(sys.argv) == 3:
		engine = read_ppm(sys.argv[2])
		third = pages[2] if len(pages) > 2 else None
		compared, differ = 0, []
		for y in range(48):
			for x in range(256):
				shown = engine.get((x, y))
				if shown is None or shown == (255, 0, 255) or (x // 8 >= 30 and 3 <= y // 8 <= 4):
					continue
				compared += 1
				if third is None or tuple(c >> 3 for c in shown) != tuple(c >> 3 for c in mp.pixel(third, x, 144 + y)):
					differ.append((x, y))
		check(third is not None and compared > 10_000 and not differ,
			  f"the engine's box against the game's third page: {compared} pixels compared, {len(differ)} differ {differ[:4]}")
	turned = [s for boxed, s in presses if boxed]
	closed = [s for boxed, s in presses if not boxed]
	check(len(turned) == 3 and all(s == [PAGE_SOUND] for s in turned) and closed and PAGE_SOUND not in closed[0],
		  f"sounds on the presses that turn pages {turned}, on the press that closes {closed[:1]}")
	nds.close()  # left open, the library crashes as Python exits and the exit code is lost
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
