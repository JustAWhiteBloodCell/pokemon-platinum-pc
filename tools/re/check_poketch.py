#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/poketch-art.md about the Pokétch's picture archive
(graphic/poketch.narc): the colour changer's colour sets and the marking map's background and sprites. Prints counts
only, never the data. Usage: check_poketch.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom, lz10_member

ARCHIVE = "graphic/poketch.narc"
COLORS, MAP_SCREEN, MAP_TILES, MARK_CELLS, MARK_ANIMATIONS, MARK_TILES = 0, 115, 117, 118, 119, 120
COLOR_SETS, SET_BYTES = 8, 0x40
FOUR_BITS = 3  # the depth word of 4-bit tiles and palettes
SCREEN_WIDTH, SCREEN_HEIGHT, TILE = 256, 192, 8
TILE_BYTES = 32


def member(narc, i):
	b = narc.member(i)
	return lz10_member(b) or b


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	ids = {path: i for i, path in rom.names.items()}
	seen, bad = collections.Counter(), collections.Counter()

	def claim(ok, what):
		seen[what] += 1
		if not ok:
			bad[what] += 1

	narc = Narc(rom.file(ids[ARCHIVE]))
	claim(narc.count > MARK_TILES, "archive: holds members 0-120")
	kinds = {COLORS: b"RLCN", MAP_SCREEN: b"RCSN", MAP_TILES: b"RGCN", MARK_CELLS: b"RECN",
			 MARK_ANIMATIONS: b"RNAN", MARK_TILES: b"RGCN"}
	for m, magic in kinds.items():
		claim(member(narc, m)[:4] == magic, f"members: {magic.decode()} at {m}")

	colors = member(narc, COLORS)
	depth, size, start = struct.unpack_from("<I", colors, 0x18)[0], *struct.unpack_from("<II", colors, 0x20)
	claim(depth == FOUR_BITS, "colours: 4-bit palettes")
	claim(size >= COLOR_SETS * SET_BYTES and 0x18 + start + COLOR_SETS * SET_BYTES <= len(colors),
		  "colours: 8 sets of 0x40 bytes (two 16-colour rows each) in the file")
	words = struct.unpack_from(f"<{COLOR_SETS * SET_BYTES // 2}H", colors, 0x18 + start)
	claim(all(w < 0x8000 for w in words), "colours: 15-bit colours, the top bit clear")

	tiles = member(narc, MAP_TILES)
	claim(struct.unpack_from("<I", tiles, 0x1C)[0] == FOUR_BITS, "map tiles: 4-bit")
	tile_count = struct.unpack_from("<I", tiles, 0x28)[0] // TILE_BYTES
	screen = member(narc, MAP_SCREEN)
	width, height = struct.unpack_from("<HH", screen, 0x18)
	data = struct.unpack_from("<I", screen, 0x20)[0]
	claim((width, height) == (SCREEN_WIDTH, SCREEN_HEIGHT), "map screen: 256 x 192, the whole lower screen")
	count = width // TILE * (height // TILE)
	claim(data == 2 * count and 0x24 + data <= len(screen), "map screen: two bytes an entry")
	for e in struct.unpack_from(f"<{count}H", screen, 0x24):
		claim((e & 0x3FF) < tile_count, "map screen: every entry's tile is in member 117")
		claim(e >> 12 == 0, "map screen: every entry takes palette row 0")

	marks = member(narc, MARK_TILES)
	claim(struct.unpack_from("<I", marks, 0x1C)[0] == FOUR_BITS, "mark tiles: 4-bit")
	cells = member(narc, MARK_CELLS)
	cell_count = struct.unpack_from("<H", cells, 0x18)[0]
	claim(cell_count > 0, "mark cells: at least one")
	print(f"{narc.count} members, {tile_count} map tiles, {cell_count} mark cells")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
