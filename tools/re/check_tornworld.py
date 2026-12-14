#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/distortion-world.md.

The Distortion World's data files (fielddata/tornworld/tw_arc.narc and tw_arc_attr.narc) are read whole with the
layouts of the doc, and overlay 9's trigger table, sequences and lift table are walked. Prints ids and counts only,
never the data. Usage: check_tornworld.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom

ARC = "fielddata/tornworld/tw_arc.narc"
ATTR = "fielddata/tornworld/tw_arc_attr.narc"
OVERLAY, BASE = 9, 0x02249960
ZONES = (573, 574, 575, 576, 577, 579, 580, 581, 582, 583)
INDEX_ROW, ZONE_HEADER = 12, 0x14
RECORD = {0: 20, 1: 40, 2: 24}  # regions, transitions, camera areas
GRID_SIDE, GRIDS, BLOCK = 32, 12, 0x8000
TRIGGER_TABLE, TRIGGER_ZONES, TRIGGER_ROW = 0x02252D38, 8, 16
OP_BYTES, OP_END, OPS, MOST_OPS = 8, 18, 18, 32
START_SCRIPT, SET_PROGRESS, SET_BIT, CLEAR_BIT, SET_FLAG = 5, 6, 9, 17, 8
LIFT_TABLE, LIFT_ROW, NO_ZONE = 0x022530A4, 12, 593
CONDITIONS = 9
# The story's chain (distortion-world.md, Story): each trigger that sets 0x4055, as zone, tile, the value it needs
# and the value it sets.
CHAIN = {(573, (40, 289, 52), 1, 2), (574, (15, 257, 58), 3, 4), (576, (65, 193, 41), 4, 6),
         (576, (65, 193, 41), 5, 6), (581, (84, 65, 76), 8, 9), (581, (85, 65, 76), 8, 9),
         (581, (86, 65, 76), 8, 9), (582, (15, 1, 24), 10, 11),
         (582, (15, 1, 17), 11, 12), (582, (15, 1, 14), 12, 13)}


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

	def members(path):
		narc = Narc(rom.file(ids[path]))
		return [narc.member(i) for i in range(narc.count)]

	arc, attr = members(ARC), members(ATTR)
	claim(len(arc) == 11, "tw_arc.narc has 11 members")
	count = struct.unpack_from("<I", arc[0])[0]
	claim(count == len(ZONES) and len(arc[0]) == 4 + INDEX_ROW * count,
	      "member 0: a count of 10, then 12-byte rows, and nothing after")
	rows = [struct.unpack_from("<IH3h", arc[0], 4 + INDEX_ROW * k) for k in range(count)]
	claim(tuple(r[0] for r in rows) == ZONES, "member 0's zones are 573-583 without 578")
	claim([r[1] + 1 for r in rows] == list(range(1, 11)), "member 0's row k names member k + 1")

	regions = transitions = 0
	for m in arc[1:]:
		sizes = struct.unpack_from("<5I", m)
		claim(sizes[0] == 0 and ZONE_HEADER + sum(sizes[1:]) == len(m),
		      "a zone member: a zero word, four section sizes, and the sections fill the rest")
		at = ZONE_HEADER
		for s in range(3):
			size = sizes[1 + s]
			if size:
				n = struct.unpack_from("<I", m, at)[0]
				claim(size == 4 + RECORD[s] * n, "sections A-C: a count, then records of 20, 40 and 24 bytes")
				for k in range(n):
					r = at + 4 + RECORD[s] * k
					if s == 0:
						face, grid, *box = struct.unpack_from("<hH6hHH", m, r)
						claim(0 <= face <= 3 and grid < GRIDS and box[6:] == [GRID_SIDE, GRID_SIDE]
						      and min(box[3:6]) >= 0,
						      "a region: face 0-3, a grid of tw_arc_attr, a box, and a 32 x 32 grid")
						regions += 1
					elif s == 1:
						v = struct.unpack_from("<20h", m, r)
						claim(v[0] == 0 and v[14] == 16 and 0 <= v[1] <= 3 and 0 <= v[18] <= 4
						      and -1 <= v[19] < (struct.unpack_from("<I", m, ZONE_HEADER)[0] if sizes[1] else 0),
						      "a transition: kind 0, a key 0-3, 16 frames, a face 0-4 and a region of the zone or -1")
						transitions += 1
			at += size
	claim(regions == 10 and transitions == 20, "the zones hold 10 regions and 20 transitions")

	claim(len(attr) == GRIDS and all(len(g) == 2 * GRID_SIDE * GRID_SIDE for g in attr),
	      "tw_arc_attr.narc: 12 grids of 32 x 32 u16")
	behaviours = collections.Counter()
	for k, g in enumerate(attr):
		for w in struct.unpack_from(f"<{GRID_SIDE * GRID_SIDE}H", g):
			if w & 0xFF:
				behaviours[(k, w & 0xFF)] += 1
	claim(behaviours == {(7, 0x5A): 6, (7, 0x5B): 6, (8, 0x08): 2, (10, 0x15): 50},
	      "the grids' behaviours: six 0x5A and six 0x5B in grid 7, two 0x08 in 8, fifty 0x15 in 10")

	ov = next(o for o in rom.overlays if o.id == OVERLAY)
	code, base = rom.file(ov.file_id), ov.ram
	claim(not ov.compressed and base == BASE, "overlay 9 is stored uncompressed and loads at 0x02249960")

	def u32(a):
		return struct.unpack_from("<I", code, a - base)[0]

	def inside(a):
		return base <= a < base + len(code)

	zones, chain, ops = [], set(), collections.Counter()
	for k in range(TRIGGER_ZONES + 1):
		zone, rows_at = u32(TRIGGER_TABLE + 8 * k), u32(TRIGGER_TABLE + 8 * k + 4)
		if k == TRIGGER_ZONES:
			claim(rows_at == 0, "the trigger table: 8 rows of a zone and a pointer, then a null pointer")
			break
		claim(inside(rows_at), "the trigger table: 8 rows of a zone and a pointer, then a null pointer")
		zones.append(zone)
		r = rows_at
		while u32(r + 12):
			x, y, z, kind, value, sequence = struct.unpack_from("<hhIHHI", code, r - base)
			claim(kind < CONDITIONS and inside(sequence), "a trigger row: a tile, a condition kind 0-8 and a sequence")
			sets, q = None, sequence
			for _ in range(MOST_OPS):
				op, arg = u32(q), u32(q + 4)
				ops[op] += 1
				if op == OP_END:
					break
				claim(op < OPS, "a sequence: ops 0-17, ended by op 18")
				if op == SET_PROGRESS:
					sets = u32(arg)
				if op in (START_SCRIPT, SET_PROGRESS, SET_BIT, CLEAR_BIT, SET_FLAG):
					claim(inside(arg), "ops 5, 6, 8, 9 and 17: the argument points to a word in the overlay")
				q += OP_BYTES
			claim(u32(q) == OP_END, "a sequence: ops 0-17, ended by op 18")
			if kind == 3 and sets is not None:
				chain.add((zone, (x, y, z), value, sets))
			r += TRIGGER_ROW
	claim(zones == [573, 574, 575, 576, 577, 579, 581, 582], "the trigger table's zones")
	claim(chain == CHAIN, "the triggers that set 0x4055 are the story's chain")

	lifts = [struct.unpack_from("<3I", code, LIFT_TABLE - base + LIFT_ROW * k) for k in range(len(ZONES))]
	claim(sorted(r[0] for r in lifts) == sorted(ZONES) and all(r[1] in ZONES + (NO_ZONE,) and r[2] in ZONES +
	      (NO_ZONE,) for r in lifts), "the lift table: a zone, the zone above and the zone below (593 for none)")
	above = {r[0]: r[1] for r in lifts}
	claim(all(above[b] == a for a, _, b in lifts if b != NO_ZONE), "the lift table: below and above agree")

	print("trigger ops used: " + ", ".join(f"{op} x{n}" for op, n in sorted(ops.items())))
	for what in seen:
		print(f"{'ok  ' if not bad[what] else 'FAIL'} {what}: {seen[what] - bad[what]} of {seen[what]}")
	return 1 if any(bad.values()) else 0


if __name__ == "__main__":
	sys.exit(main())
