#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/moving-textures.md, on data/fldtanime.narc and the ROM's texture sets.
Prints counts only, never data.
Usage: check_moving_textures.py ROM.nds"""
import pathlib
import sys

from check_textures import Claims, header, instances, texture_set
from ndsfs import Narc, Rom, span, u32

ARCHIVE = "data/fldtanime.narc"
ROW, NAME, STEPS, NONE = 52, 16, 18, 0xFF


def quiet(ok, what):
	return ok


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	claim = Claims()
	archive = Narc(rom.file(next(i for i, path in rom.names.items() if str(path).endswith(ARCHIVE))))
	table = bytes(archive.member(0))
	count = u32(table, 0)
	claim(len(table) == 4 + ROW * count and archive.count == count + 1, "the table: a count, its rows, and a member for each")
	zones = {}
	for place, d, _ in instances(rom, (b"BTX0", b"BMD0")):
		if ARCHIVE in str(place[0]):
			continue
		blocks = header(d, quiet, 1 if d[:4] == b"BTX0" else 2)
		if b"TEX0" in blocks:
			for name, shape in texture_set(d, blocks[b"TEX0"], quiet)[0].items():
				zones.setdefault(name, set()).add(shape)
	for k in range(count):
		row = bytes(span(table, 4 + ROW * k, ROW))
		name = row[:NAME].rstrip(b"\0")
		pairs = [(row[NAME + 2 * i], row[NAME + 2 * i + 1]) for i in range(STEPS)]
		used = [p for p in pairs if p[0] != NONE]
		claim(0 < len(used) and pairs[:len(used)] == used and all(p == (NONE, NONE) for p in pairs[len(used):]),
		      "a row's pairs come first, then FF FF")
		claim(all(t > 0 for _, t in used), "every time is at least 1")
		d = bytes(archive.member(k + 1))
		pictures = list(texture_set(d, header(d, claim, 1)[b"TEX0"], quiet)[0].values())
		claim(all(p < len(pictures) for p, _ in used), "every picture number is a texture of the row's member")
		claim(name in zones, "the name is a texture's of a zone or a model")
		shapes = {s[:3] for s in zones.get(name, ())}
		claim({p[:3] for p in pictures} <= shapes, "the pictures have the format and size of that texture")
		if name not in zones or not {p[:3] for p in pictures} <= shapes:
			print("  row", k, len(pictures), {p[:3] for p in pictures}, shapes)
	return claim.report()


if __name__ == "__main__":
	sys.exit(main())
