#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/town-map.md about the town map's files: the block table
(data/tmap_block.dat), its flag twin (data/tmap_flags.dat), the picture archive (graphic/tmap_gra.narc), and the
tables in overlay 80 and ARM9 the map reads. Prints counts only, never the data. Usage: check_town_map.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom

BLOCKS = "data/tmap_block.dat"
FLAGS = "data/tmap_flags.dat"
PICTURES = "graphic/tmap_gra.narc"
RECORD = 0x18
OVERLAY, ICONS, ICON = 80, 0x021D31D8, 0x14
EXTRA, EXTRAS = 0x021D3080, 13
SLOT_FLAGS = 0x020EFA84
TOWNS, TOWN, TOWN_ROWS = 0x020E97B4, 16, 20
SLOTS = 20
ZONES = 593
KINDS = {"RLCN": [0, 1, 2, 3], "RGCN": [4, 7, 10, 13, 16, 19, 20, 21], "RECN": [5, 8, 11, 14, 17],
         "RNAN": [6, 9, 12, 15, 18], "RCSN": list(range(22, 30))}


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

	blocks = rom.file(ids[BLOCKS])
	count = struct.unpack_from("<I", blocks)[0]
	claim(len(blocks) == 4 + count * RECORD, "blocks: a u32 count, then 0x18-byte records")
	places = []
	for i in range(count):
		x, z, kind = struct.unpack_from("<3H", blocks, 4 + i * RECORD)
		mask = struct.unpack_from("<H", blocks, 4 + i * RECORD + 0x14)[0]
		places.append((x, z))
		claim(1 <= x <= 28 and 6 <= z <= 28, "blocks: x 1-28 and z 6-28, the cursor's range")
		claim(kind in (0, 1, 2), "blocks: kind 0, 1 or 2")
		claim(mask in (0, 1, 2, 4, 8), "blocks: mask 0 or one of bits 0-3")
	claim(len(set(places)) == count, "blocks: no two on the same block")
	flags = rom.file(ids[FLAGS])
	claim(struct.unpack_from("<I", flags)[0] == count and len(flags) == 4 + 4 * count,
		  "flags: the blocks' count, then 4 bytes a block")

	narc = Narc(rom.file(ids[PICTURES]))
	claim(narc.count == 30, "pictures: 30 members")
	for magic, members in KINDS.items():
		for m in members:
			claim(m < narc.count and narc.member(m)[:4] == magic.encode(), f"pictures: {magic} members")

	overlay = next(o for o in rom.overlays if o.id == OVERLAY)
	code = rom.file(overlay.file_id)
	claim(not overlay.packed and overlay.ram <= EXTRA and ICONS + SLOTS * ICON <= overlay.ram + len(code),
		  "overlay 80: unpacked, holds both tables")
	arm9_offset, _, arm9_ram, arm9_size = rom.header.arm9
	arm9 = rom.data[arm9_offset:arm9_offset + arm9_size]
	order = arm9[SLOT_FLAGS - arm9_ram:SLOT_FLAGS - arm9_ram + SLOTS]
	outside = {struct.unpack_from("<H", arm9, TOWNS - arm9_ram + TOWN * r + 6)[0] for r in range(TOWN_ROWS)}
	for s in range(SLOTS):
		zone, flag, turn, look, kind, x, y = struct.unpack_from("<IIBBHII", code, ICONS - overlay.ram + s * ICON)
		claim(zone < ZONES and kind <= 3 and look <= 1 and turn <= 7, "icons: zone, kind 0-3, look 0-1, turn 0-7")
		claim(flag == order[s], "icons: the Fly flag number is ARM9 0x020EFA84's byte for the slot")
		claim(zone in outside, "icons: the zone is a heal point row's outside zone")
		claim(x < 256 and y < 256, "icons: on the screen before the offsets")
	for e in range(EXTRAS):
		x, z, zone = struct.unpack_from("<HHI", code, EXTRA - overlay.ram + 8 * e)
		claim((x, z) in places and 0 < zone < ZONES, "extra zones: on a block of the table, a zone")
	print(f"{count} blocks, {SLOTS} icons, {EXTRAS} extra zones")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
