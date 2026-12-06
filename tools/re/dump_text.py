#!/usr/bin/env python3
"""Write every message of the ROM as text to .harness/text/, never to the repository (docs/re/text.md).

Characters come from two sources, both observed, neither copied: codes 1-244 from the ROM's own table of them
(data/UTF16.dat, UTF-16 in code order), and the rest from a labels file a person writes by reading the game's font,
which --font draws to .harness/text/font.png. Before writing, the labels are checked against the ROM: the banner's
English title words must turn up in the decoded messages, or nothing is written.

Usage: dump_text.py ROM.nds [--font] [--labels FILE] [--out DIR]"""
import argparse
import pathlib
import struct
import sys
import zlib

from check_text import BANKS, NEWLINE, PAGE_WAIT, SCROLL_WAIT, read_bank, read_font, glyph_pixels, tokens
from ndsfs import Narc, Rom

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / ".harness/text"
ROM_TABLE = "data/UTF16.dat"


def rom_table(rom, ids):
	data = rom.file(ids[ROM_TABLE])
	words = struct.unpack_from(f"<{len(data) // 2}H", data)
	if words[0] != 0xFEFF:
		raise SystemExit(f"{ROM_TABLE} does not start with a byte order mark")
	return {code: chr(w) for code, w in enumerate(words) if code}


def read_labels(path):
	labels = {}
	for line in path.read_text(encoding="utf-8").splitlines():
		if line and not line.startswith("#"):
			code, text = line.split("\t", 1)
			labels[int(code, 16)] = text
	return labels


def write_sheet(rom, ids, path):
	"""The font as a PNG: 16 glyphs a row, code 16r+1 first in row r, three pixels a dot, a line under each row."""
	glyphs, _ = read_font(rom, ids)
	cols, cell, scale = 16, 20, 3
	rows = (len(glyphs) + cols - 1) // cols
	img = [bytearray([255]) * (cols * cell * scale) for _ in range(rows * cell * scale)]
	for i, g in enumerate(glyphs):
		cx, cy = (i % cols) * cell, (i // cols) * cell
		for y, row in enumerate(glyph_pixels(g)):
			for x, v in enumerate(row):
				shade = {1: 0, 2: 110}.get(v, 255)
				for a in range(scale):
					for b in range(scale):
						img[(cy + y) * scale + a][(cx + x) * scale + b] = shade
		for x in range(cell * scale):
			img[(cy + cell - 1) * scale][cx * scale + x] = 180

	def chunk(tag, data):
		return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

	raw = b"".join(b"\0" + bytes(r) for r in img)
	head = struct.pack(">IIBBBBB", len(img[0]), len(img), 8, 0, 0, 0, 0)
	path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def render(words, table):
	out = []
	for tok in tokens(words):
		if tok[0] == "char":
			out.append(table.get(tok[1], f"{{{tok[1]:04X}}}"))
		elif tok[0] == "layout":
			out.append({NEWLINE: "\\n", PAGE_WAIT: "{page}", SCROLL_WAIT: "{scroll}"}[tok[1]])
		elif tok[0] == "packed":
			out.append("".join(table.get(c, f"{{{c:04X}}}") for c in tok[1]))
		else:
			out.append(f"{{{tok[1]:04X}:{','.join(str(p) for p in tok[2])}}}")
	return "".join(out)


def main():
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("rom")
	parser.add_argument("--font", action="store_true", help="draw the font to OUT/font.png and stop")
	parser.add_argument("--labels", type=pathlib.Path, default=OUT / "glyphs.txt")
	parser.add_argument("--out", type=pathlib.Path, default=OUT)
	args = parser.parse_args()
	out = args.out.resolve()
	if out.is_relative_to(ROOT) and not out.is_relative_to(ROOT / ".harness"):
		raise SystemExit("text goes under .harness/, never into the repository")
	rom = Rom(pathlib.Path(args.rom).read_bytes())
	ids = {path: i for i, path in rom.names.items()}
	out.mkdir(parents=True, exist_ok=True)
	if args.font:
		write_sheet(rom, ids, out / "font.png")
		print(f"wrote {out / 'font.png'}")
		return 0
	table = rom_table(rom, ids)
	if args.labels.exists():
		table.update(read_labels(args.labels))
	banks = {}
	for path in BANKS:
		a = Narc(rom.file(ids[path]))
		banks[path] = [[render(w, table) for w in read_bank(a.member(b))[1]] for b in range(a.count)]
	# The labels must reproduce text the ROM states plainly: the banner's English title.
	title = rom.data[rom.header.banner + 0x340:rom.header.banner + 0x440].decode("utf-16-le").rstrip("\0")
	words = [w for w in title.replace("\n", " ").split(" ") if len(w) >= 5]
	text = "\n".join(m for bank in banks[BANKS[0]] for m in bank)
	missing = [w for w in words if w not in text]
	if missing:
		raise SystemExit(f"labels fail the check against the banner: {missing} not found; nothing written")
	for path, decoded in banks.items():
		folder = out / pathlib.Path(path).stem
		folder.mkdir(exist_ok=True)
		for b, messages in enumerate(decoded):
			(folder / f"{b:04d}.txt").write_text("\n".join(messages) + "\n", encoding="utf-8")
	print(f"wrote {sum(len(d) for d in banks.values())} banks to {out}; banner words {words} found")
	return 0


if __name__ == "__main__":
	sys.exit(main())
