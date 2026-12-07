#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/pokedex.md about the Pokédex's files: the regional order, the list
archive (zukan_data.narc and its Giratina twin) with its heights, weights, shapes, orders and groups, and the area
files' shape. Prints counts
only, never the data. Usage: check_dex.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom

LISTS = "application/zukanlist/zkn_data/zukan_data.narc"
LISTS_GIRA = "application/zukanlist/zkn_data/zukan_data_gira.narc"
REGIONAL = "poketool/pl_pokezukan.narc"
ORDER = "poketool/shinzukan.narc"
PERSONAL = "poketool/personal/pl_personal.narc"
SPECIES = 493
GIRATINA = 487
MEMBERS = 58
HEIGHT, WEIGHT, SHAPE = 0, 1, 2
PICTURE = range(3, 11)  # one word a species each: the drawing's
NATIONAL, REGIONAL_LIST, BY_NAME = 11, 12, 13
HEAVIEST, LIGHTEST, TALLEST, SHORTEST = 14, 15, 16, 17
INITIALS = range(18, 27)
TYPE_GROUPS = range(27, 44)
TYPES = [t for t in range(18) if t != 9]  # 9 is no species' type
SHAPES = range(44, 58)
AREAS = [f"application/zukanlist/zkn_data/zukan_enc_{g}.narc" for g in ("platinum", "diamond", "pearl")]
AREA_GROUPS, AREA_FIRST, AREA_COUNT, AREA_RECORD = 10, 4, 51, 0x24


def words(b):
	return list(struct.unpack(f"<{len(b) // 2}H", b)) if len(b) % 2 == 0 else []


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

	regional = words(archive(REGIONAL).member(0))
	order = words(archive(ORDER).member(0))
	count = max(regional, default=0)
	claim(len(order) == count + 1, "regional order: one word for each regional number and one before")
	claim(all(regional[s] == n for n, s in enumerate(order) if n), "regional order: number n lists the species numbered n")
	personal = archive(PERSONAL)
	types = {s: (personal.member(s)[6], personal.member(s)[7]) for s in range(1, SPECIES + 1)}
	species = list(range(1, SPECIES + 1))

	for path, name in ((LISTS, "lists"), (LISTS_GIRA, "Giratina's lists")):
		a = archive(path)
		claim(a.count == MEMBERS, f"{name}: {MEMBERS} members")
		if a.count != MEMBERS:
			continue
		m = [a.member(i) for i in range(MEMBERS)]
		claim(all(len(m[i]) == 4 * (SPECIES + 1) for i in (HEIGHT, WEIGHT)), f"{name}: heights and weights, a u32 a species")
		claim(len(m[SHAPE]) == SPECIES + 1 and max(m[SHAPE]) < len(SHAPES), f"{name}: a shape byte a species, 0-13")
		claim(all(len(m[i]) == 2 * (SPECIES + 1) for i in PICTURE), f"{name}: members 3-10, a word a species")
		if len(m[HEIGHT]) != 4 * (SPECIES + 1) or len(m[WEIGHT]) != 4 * (SPECIES + 1):
			continue
		height = struct.unpack(f"<{SPECIES + 1}I", m[HEIGHT])
		weight = struct.unpack(f"<{SPECIES + 1}I", m[WEIGHT])
		lists = [words(x) for x in m]
		claim(lists[NATIONAL] == species, f"{name}: member 11 is the national order")
		claim(lists[REGIONAL_LIST] == order[1:], f"{name}: member 12 is the regional order")
		claim(sorted(lists[BY_NAME]) == species, f"{name}: member 13 lists every species once")
		for i, key, falling in ((HEAVIEST, weight, True), (LIGHTEST, weight, False), (TALLEST, height, True),
								(SHORTEST, height, False)):
			want = sorted(species, key=lambda s: (-key[s] if falling else key[s], s))
			claim(lists[i] == want, f"{name}: members 14-17 by weight and height, ties by species")
		claim(sum((lists[i] for i in INITIALS), []) == lists[BY_NAME], f"{name}: members 18-26 split member 13 in order")
		for i, t in zip(TYPE_GROUPS, TYPES):
			claim(lists[i] == [s for s in species if t in types[s]], f"{name}: members 27-43, a type's species in order")
		for i in SHAPES:
			claim(lists[i] == [s for s in species if m[SHAPE][s] == i - SHAPES.start],
				  f"{name}: members 44-57, a shape's species in order")
		if path == LISTS_GIRA:
			plain = [archive(LISTS).member(i) for i in (HEIGHT, WEIGHT, SHAPE)]
			same = all(m[k][j:j + w] == plain[n][j:j + w] for n, (k, w) in enumerate(((HEIGHT, 4), (WEIGHT, 4), (SHAPE, 1)))
					   for j in range(0, len(plain[n]), w) if j != GIRATINA * w)
			claim(same, "Giratina's lists: heights, weights and shapes differ only for species 487")
	for path in AREAS:
		a = archive(path)
		name = path.rsplit("/", 1)[1]
		claim(a.count == AREA_FIRST + AREA_GROUPS * (SPECIES + 2), f"{name}: 4 members, then 10 groups of 495")
		claim(len(a.member(2)) == AREA_COUNT * AREA_RECORD, f"{name}: member 2, 51 records of 0x24 bytes")
		for i in range(AREA_FIRST, a.count):
			b = a.member(i)
			w = list(struct.unpack(f"<{len(b) // 4}I", b)) if len(b) % 4 == 0 else []
			claim(bool(w) and w[-1] == 0 and all(0 < x < AREA_COUNT for x in w[:-1]) and w[:-1] == sorted(set(w[:-1])),
				  f"{name}: area lists, u32 numbers 1-50 rising, then 0")
	print(f"{count} regional numbers, {SPECIES} species")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
