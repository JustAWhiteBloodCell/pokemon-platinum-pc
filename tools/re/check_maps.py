#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/maps.md: every map block, world grid, area record and building list,
and how the zone table reaches them. Prints ids and counts only, never the data. Usage: check_maps.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom

BLOCKS = "fielddata/land_data/land_data.narc"
MATRICES = "fielddata/mapmatrix/map_matrix.narc"
AREAS = "fielddata/areadata/area_data.narc"
AREA_BUILDINGS = "fielddata/areadata/area_build_model/area_build.narc"
AREA_TEXTURES = "fielddata/areadata/area_map_tex/map_tex_set.narc"
BUILDINGS = "fielddata/build_model/build_model.narc"
ZONE_TABLE = 0x020E601C
ZONES = 593
ZONE_SIZE = 24
SIDE = 32  # tiles a block is wide and deep
PLACEMENT = 48
ONE = 0x1000  # 1.0 in the 20.12 fixed point the positions use
NONE = 0xFFFF
# The one block whose building section is longer than its whole records (by two bytes).
LONG_BUILDINGS = {506: 2}
# Zone 0 is the one zone a grid's zone plane names without the zone naming that grid.
ANY_ZONE = 0
# Zones on the outdoor grid that its zone plane does not name, so reach no block through it.
UNPLACED_ZONES = 17
# Placements (zone, block, model) whose model is missing from the building list of the zone's area.
OUTSIDE_AREA_LIST = 5
NAME_LENGTH = 4  # offset of a grid's name length; the name follows it
PRINTABLE = range(0x20, 0x7F)  # printable ASCII
# The lowest and highest value of area words 2 and 3 over all areas (maps.md, Areas).
AREA_WORD_RANGES = {2: (0, 9), 3: (0, 2)}
ZONE_FLAGS = 0x16  # the zone header's u16 whose bits 0-6 are the map type
MAP_TYPE_MASK = 0x7F
CAVE, ROOM = 3, 4  # map types
OUTDOOR = {1, 2}
# Grids of one size, by the map types of the zones that name them (maps.md, Grids): (width, height): (grids of that
# size, of them named by a zone, named only by these types, the types, named by a zone of these types too, the types).
GRIDS_BY_KIND = {(1, 1): (222, 205, 204, {CAVE, ROOM}, None, None),
                 (2, 2): (33, 31, 22, {CAVE}, 9, OUTDOOR)}


def read_block(m):
	"""The four sections of a block, or raise ValueError."""
	if len(m) < 16:
		raise ValueError("short header")
	sizes = struct.unpack_from("<4I", m)
	if 16 + sum(sizes) != len(m):
		raise ValueError("sizes do not fill the block")
	out, o = [], 16
	for s in sizes:
		out.append(m[o:o + s])
		o += s
	return out


def read_heights(d):
	"""BDHC: (points, normals, constants, plates, strips, access list), every byte used, or raise ValueError."""
	if len(d) < 16 or d[:4] != b"BDHC":
		raise ValueError("no BDHC header")
	n = struct.unpack_from("<6H", d, 4)
	sizes = (8, 12, 4, 8, 8, 2)
	if 16 + sum(a * b for a, b in zip(n, sizes)) != len(d):
		raise ValueError("counts do not fill the section")
	o, parts = 16, []
	for count, size, fmt in zip(n, sizes, ("<2i", "<3i", "<i", "<4H", "<iHH", "<H")):
		parts.append([struct.unpack_from(fmt, d, o + size * k) for k in range(count)])
		o += size * count
	return parts


def read_matrix(m):
	"""(width, height, zones or None, heights or None, blocks), every byte used, or raise ValueError."""
	if len(m) < 5:
		raise ValueError("short header")
	w, h, has_zones, has_heights, name = m[:5]
	if has_zones > 1 or has_heights > 1:
		raise ValueError("flag not 0 or 1")
	c, o = w * h, 5 + name
	if o + c * (2 * has_zones + has_heights + 2) != len(m):
		raise ValueError("planes do not fill the grid")
	zones = list(struct.unpack_from(f"<{c}H", m, o)) if has_zones else None
	o += 2 * c * has_zones
	heights = list(m[o:o + c]) if has_heights else None
	o += c * has_heights
	return w, h, zones, heights, list(struct.unpack_from(f"<{c}H", m, o))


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

	blocks, matrices, areas, lists = archive(BLOCKS), archive(MATRICES), archive(AREAS), archive(AREA_BUILDINGS)
	models, textures = archive(BUILDINGS).count, archive(AREA_TEXTURES).count

	placements = {}
	for i in range(blocks.count):
		try:
			perm, build, model, heights = read_block(blocks.member(i))
		except ValueError:
			claim(False, "blocks: a 16-byte header of four sizes that, with it, fill the block")
			continue
		claim(True, "blocks: a 16-byte header of four sizes that, with it, fill the block")
		claim(len(perm) == 2 * SIDE * SIDE, "permissions: 32 x 32 words")
		words = struct.unpack_from(f"<{SIDE * SIDE}H", perm)
		claim(all(w & 0x7F00 == 0 for w in words), "permission word: bits 8-14 are zero")
		claim(len(build) % PLACEMENT == LONG_BUILDINGS.get(i, 0), "buildings: whole 48-byte records, but block 506")
		placed = []
		for k in range(len(build) // PLACEMENT):
			model_id, x, y, z, rx, ry, rz, sx, sy, sz, flag, tail = struct.unpack_from("<I9iII", build, PLACEMENT * k)
			claim(model_id < models, "placement: a member of build_model.narc")
			claim((rx, ry, rz) == (0, 0, 0), "placement: rotation words zero")
			claim((sx, sy, sz) == (ONE, ONE, ONE), "placement: scale words 1.0")
			claim(flag in (0, 1) and tail == 0, "placement: word 40 is 0 or 1, word 44 zero")
			placed.append(model_id)
		placements[i] = placed
		claim(model[:4] == b"BMD0" and len(model) >= 12 and struct.unpack_from("<I", model, 8)[0] == len(model),
		      "model: a BMD0 whose own size fills the section")
		try:
			points, normals, consts, plates, strips, access = read_heights(heights)
		except ValueError:
			claim(False, "heights: BDHC whose counts fill the section")
			continue
		claim(True, "heights: BDHC whose counts fill the section")
		for p0, p1, n, c in plates:
			claim(p0 < len(points) and p1 < len(points) and n < len(normals) and c < len(consts),
			      "plate: indices in range")
			if p0 < len(points) and p1 < len(points):
				claim(points[p0][0] <= points[p1][0] and points[p0][1] <= points[p1][1], "plate: first point the low corner")
		for nx, ny, nz in normals:
			claim(abs((nx * nx + ny * ny + nz * nz) ** 0.5 / ONE - 1) < 0.01, "normal: unit length within 1%")
		claim(all(a < len(plates) for (a,) in access), "access list: plate indices")
		end, low = 0, None
		for value, count, start in strips:
			claim(start == end, "strips: consecutive runs of the access list")
			claim(low is None or value > low, "strips: values strictly rising")
			run = [a for (a,) in access[start:start + count]]
			want = [j for j, (p0, p1, _, _) in enumerate(plates)
			        if p0 < len(points) and p1 < len(points) and points[p0][1] <= value
			        and (low is None or points[p1][1] > low)]
			claim(run == want, "strip k: exactly the plates with z min <= v[k] and z max > v[k-1], in index order")
			end, low = start + count, value
		claim(end == len(access), "strips: cover the access list")
		claim(not plates or (strips and strips[-1][0] >= max(points[p1][1] for _, p1, _, _ in plates)),
		      "strips: the last value is at or past every plate's z max")

	grids = []
	for i in range(matrices.count):
		try:
			grid = read_matrix(matrices.member(i))
		except ValueError:
			claim(False, "grids: header, name and planes fill the member")
			grids.append(None)
			continue
		claim(True, "grids: header, name and planes fill the member")
		m = matrices.member(i)
		claim(all(c in PRINTABLE for c in m[NAME_LENGTH + 1:NAME_LENGTH + 1 + m[NAME_LENGTH]]), "grid name: printable ASCII")
		w, h, zones, heights, cells = grid
		claim(w > 0 and h > 0, "grids: width and height not zero")
		claim(all(c < blocks.count or c == NONE for c in cells), "grid cells: a block, or FFFF for none")
		claim(zones is None or all(z < ZONES for z in zones), "zone plane: zone ids")
		grids.append(grid)

	area_records = []
	for i in range(areas.count):
		m = areas.member(i)
		claim(len(m) == 8, "areas: 8 bytes")
		rec = struct.unpack_from("<4H", m)
		claim(rec[0] < lists.count and rec[1] < textures, "area: word 0 a building list, word 1 a texture set")
		area_records.append(rec)
	for word, (low, high) in AREA_WORD_RANGES.items():
		values = [rec[word] for rec in area_records]
		claim((min(values), max(values)) == (low, high), f"area word {word}: from {low} to {high}")
	area_lists = []
	for i in range(lists.count):
		m = lists.member(i)
		n = struct.unpack_from("<H", m)[0] if len(m) >= 2 else -1
		claim(len(m) == 2 + 2 * n, "building lists: a count and as many words")
		v = struct.unpack_from(f"<{max(n, 0)}H", m, 2) if len(m) == 2 + 2 * n else ()
		claim(all(x < models for x in v), "building list: members of build_model.narc")
		area_lists.append(set(v))

	h = rom.header
	arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
	base = ZONE_TABLE - h.arm9[2]
	outside = unplaced = 0
	kinds = collections.defaultdict(set)  # grid: the map types of the zones that name it
	for z in range(ZONES):
		area, matrix = arm9[base + ZONE_SIZE * z], struct.unpack_from("<H", arm9, base + ZONE_SIZE * z + 2)[0]
		kinds[matrix].add(struct.unpack_from("<H", arm9, base + ZONE_SIZE * z + ZONE_FLAGS)[0] & MAP_TYPE_MASK)
		grid = grids[matrix]
		if grid is None:
			continue
		w, gh, zones, _, cells = grid
		mine = [c for k, c in enumerate(cells) if c != NONE and (zones is None or zones[k] == z)]
		if not mine and z != ANY_ZONE:
			unplaced += 1
			claim(zones is not None, "zones that reach no block are on a grid with a zone plane")
		names = area_lists[area_records[area][0]]
		outside += sum(model not in names for c in mine for model in placements.get(c, []))
	claim(unplaced == UNPLACED_ZONES, "zones: all but zone 0 and 17 others reach at least one block")
	claim(outside == OUTSIDE_AREA_LIST, "placements a zone reaches: all in its area's building list, but five")
	by_kind = []
	for size, (count, named, only, only_types, also, also_types) in GRIDS_BY_KIND.items():
		mine = [i for i, g in enumerate(grids) if g is not None and g[:2] == size]
		got = (len(mine), sum(i in kinds for i in mine), sum(i in kinds and kinds[i] <= only_types for i in mine),
		       sum(bool(kinds[i] & also_types) for i in mine if i in kinds) if also_types else None)
		claim(got == (count, named, only, also), f"grids {size[0]} x {size[1]}: {count}, {named} named by a zone, {only} "
		      f"only by map types {sorted(only_types)}" + (f", {also} by types {sorted(also_types)} too" if also_types else ""))
		by_kind.append(f"{size[0]} x {size[1]}: {got[0]}, {got[1]} named, {got[2]} only by {sorted(only_types)}"
		               + (f", {got[3]} by {sorted(also_types)} too" if also_types else ""))
	for i, grid in enumerate(grids):
		if grid is None or grid[2] is None:
			continue
		for k, z in enumerate(grid[2]):
			header = struct.unpack_from("<H", arm9, base + ZONE_SIZE * z + 2)[0]
			claim(header == i or z == ANY_ZONE, "zone plane: each zone in it names that grid, but zone 0")
	print(f"{blocks.count} blocks, {matrices.count} grids, {areas.count} areas, {lists.count} building lists; "
	      f"{sum(len(p) for p in placements.values())} placements, {outside} outside their area's list")
	print("area words: " + ", ".join(f"{word} from {min(r[word] for r in area_records)} to {max(r[word] for r in area_records)}"
	                                 for word in AREA_WORD_RANGES))
	print("grids by the map types of their zones: " + "; ".join(by_kind))
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
