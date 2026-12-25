#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/species.md: every species record, experience table, evolution record
and learnset. Prints ids and counts only, never the data. Usage: check_species.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom

PERSONAL = "poketool/personal/pl_personal.narc"
GROWTH = "poketool/personal/pl_growtbl.narc"
EVOLUTION = "poketool/personal/evo.narc"
LEARNSETS = "poketool/personal/wotbl.narc"
MOVES = "poketool/waza/pl_waza_tbl.narc"
ITEMS = "itemtool/itemdata/pl_item_data.narc"
REGIONAL = "poketool/pl_pokezukan.narc"
REGIONAL_COUNT = 210  # the regional numbers run 1 to this
SPECIES = 493
RECORD = 44
TYPES = 18  # ids 0-17
GENDER_RATIOS = {0, 31, 63, 127, 191, 254, 255}
LEVELS = 101  # experience for levels 0-100
NO_ABILITY = {494, 495}
# The one learnset whose levels are not in rising order (one pair swapped), as stored.
UNSORTED_LEARNSET = 354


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

	def archive(path):
		return Narc(rom.file(ids[path]))

	personal, growth, evolution, learnsets = archive(PERSONAL), archive(GROWTH), archive(EVOLUTION), archive(LEARNSETS)
	moves, items = archive(MOVES).count, archive(ITEMS).count
	records = personal.count
	claim(records == evolution.count == learnsets.count, "species, evolution and learnset archives have as many members")
	claim(not any(personal.member(0)), "species record 0 is all zero")
	for i in range(1, records):
		m = personal.member(i)
		claim(len(m) == RECORD, "species records are 44 bytes")
		claim(all(t < TYPES for t in m[6:8]), "bytes 6-7: two type ids below 18")
		ev = struct.unpack_from("<H", m, 0x0A)[0]
		claim(ev < 0x1000, "word 0x0A: twelve bits, six 2-bit fields")
		held = struct.unpack_from("<HH", m, 0x0C)
		claim(all(x < items for x in held), "words 0x0C and 0x0E: item ids")
		claim(m[0x10] in GENDER_RATIOS, "byte 0x10 is one of seven gender values")
		claim(m[0x13] <= 5 and m[0x13] < growth.count, "byte 0x13 picks an experience table, 0-5")
		claim(m[0x14] <= 15 and m[0x15] <= 15, "bytes 0x14-0x15 are 0-15")
		claim((m[0x16] == 0) == (i in NO_ABILITY), "byte 0x16 is zero only in records 494 and 495")
		claim(m[0x1A:0x1C] == b"\0\0", "bytes 0x1A-0x1B are zero")
		claim(m[0x28] < 16 and m[0x29:] == b"\0\0\0", "bit set 0x1C-0x28 is 100 bits: byte 0x28 uses four, then zero")
		claim(i <= SPECIES or any(m), "records past 493 are not empty")
	for i in range(growth.count):
		m = growth.member(i)
		claim(len(m) == 4 * LEVELS, "experience tables are 101 words")
		v = struct.unpack_from(f"<{LEVELS}I", m)
		claim(v[0] == 0 and v[1] == 0 and all(a < b for a, b in zip(v[1:], v[2:])),
		      "experience tables: zero for levels 0 and 1, then rising")
	for i in range(evolution.count):
		m = evolution.member(i)
		claim(len(m) == RECORD and m[42:] == b"\0\0", "evolution records: seven 6-byte entries and two zero bytes")
		for k in range(7):
			method, _, target = struct.unpack_from("<HHH", m, 6 * k)
			claim((method == 0) == (target == 0), "evolution entry: method zero if and only if target zero")
			claim(method <= 26 and target <= SPECIES, "evolution entry: method 0-26, target a species id")
		entries = [struct.unpack_from("<H", m, 6 * k)[0] for k in range(7)]
		claim(all(e or not any(entries[k + 1:]) for k, e in enumerate(entries)), "evolution entries: used ones first")
	for i in range(learnsets.count):
		m = learnsets.member(i)
		v = struct.unpack_from(f"<{len(m) // 2}H", m) if len(m) % 2 == 0 else ()
		end = v.index(0xFFFF) if 0xFFFF in v else None
		claim(end is not None, "learnsets end with FFFF")
		if end is None:
			continue
		claim(len(m) == (2 * (end + 1) + 3) // 4 * 4 and not any(m[2 * (end + 1):]),
		      "learnsets: zero bytes after FFFF up to a multiple of 4")
		levels = [x >> 9 for x in v[:end]]
		claim(all(0 < (x & 0x1FF) < moves for x in v[:end]), "learnset entry: low 9 bits a move id")
		claim(all(1 <= lv <= 100 for lv in levels), "learnset entry: high 7 bits a level 1-100")
		claim((levels == sorted(levels)) == (i != UNSORTED_LEARNSET), "learnsets rise in level, all but record 354")
	regional = archive(REGIONAL)
	claim(regional.count == 1, "the regional Pokédex archive has one member")
	m = regional.member(0)
	claim(len(m) == 2 * (SPECIES + 1), "regional numbers: one word for species 0-493")
	v = struct.unpack_from(f"<{len(m) // 2}H", m) if len(m) % 2 == 0 else ()
	numbers = sorted(x for x in v if x)
	claim(bool(v) and v[0] == 0 and numbers == list(range(1, len(numbers) + 1)),
	      "regional numbers: species 0 has none; the others run 1 to their count, each once")
	claim(len(numbers) == REGIONAL_COUNT and numbers[-1:] == [REGIONAL_COUNT],
	      f"regional numbers: {REGIONAL_COUNT} of them, the last {REGIONAL_COUNT}")
	print(f"{records} species records ({SPECIES} species), {growth.count} experience tables, {moves} moves, {items} items")
	print(f"  regional numbers: {len(numbers)}, highest {max(numbers, default=0)}")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
