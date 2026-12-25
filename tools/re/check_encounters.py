#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/encounter-tables.md: every record of the three encounter archives, and
the zone header table in the ARM9 code that points zones at them. Prints ids and counts only, never table contents.
Usage: check_encounters.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom

ARCHIVES = ["fielddata/encountdata/pl_enc_data.narc", "fielddata/encountdata/d_enc_data.narc",
            "fielddata/encountdata/p_enc_data.narc"]
SPECIES = "poketool/personal/pl_personal.narc"
RECORD = 424
GRASS_SLOTS = 12
# Single species ids replacing grass slots, by group: (offset, count).
REPLACEMENTS = {"swarm": (0x64, 2), "day": (0x6C, 2), "night": (0x74, 2), "radar": (0x7C, 4), "dual slot": (0xA4, 10)}
WATER = {"surf": 0xCC, "unused (rock smash)": 0xF8, "old rod": 0x124, "good rod": 0x150, "super rod": 0x17C}
WATER_SLOTS = 5
# The zone header table, in RAM where the ARM9 code loads (rom.md: ARM9 RAM address 0x02000000).
ZONE_TABLE = 0x020E601C
ZONES = 593
ZONE_SIZE = 24
NO_TABLE = 0xFFFF
# For G4: the first grass route's zone, its record, and the grass levels the page gives for it and the next record.
FIRST_ROUTE_ZONE = 342
FIRST_ROUTE_RECORD = 140
FIRST_ROUTE_LEVELS = {2, 3}
NEXT_ROUTE_RECORD = 141
NEXT_ROUTE_LEVELS = {2, 3, 4}


def u32s(b, offset, n):
	return list(struct.unpack_from(f"<{n}I", b, offset))


def check_record(m, valid_species, claim):
	claim(len(m) == RECORD, "records are 424 bytes")
	if len(m) != RECORD:
		return
	rate = u32s(m, 0, 1)[0]
	slots = [u32s(m, 4 + 8 * i, 2) for i in range(GRASS_SLOTS)]
	grass = rate != 0
	claim(rate <= 100, "grass rate is at most 100")
	if grass:
		claim(all(1 <= lv <= 100 for lv, _ in slots), "grass slots: level 1-100 in a whole word")
		claim(all(sp in valid_species for _, sp in slots), "grass slots: a species id with a species record")
	else:
		claim(not any(m[4:0x8C]) and not any(m[0xA4:0xCC]), "no grass rate: grass slots and every replacement are zero")
	for name, (offset, n) in REPLACEMENTS.items():
		ids = u32s(m, offset, n)
		if grass:
			claim(all(sp in valid_species for sp in ids), f"{name}: species ids with species records")
	claim(all(v in (0, 100) for v in u32s(m, 0x8C, 2)), "words 0x8C and 0x90 are 0 or 100")
	claim(not any(m[0x94:0xA0]), "bytes 0x94-0x9F are zero")
	claim(u32s(m, 0xA0, 1)[0] <= 8, "word 0xA0 is 0-8")
	for name, offset in WATER.items():
		rate = u32s(m, offset, 1)[0]
		block = m[offset + 4:offset + 4 + 8 * WATER_SLOTS]
		claim(rate <= 100, "water rates are at most 100")
		if rate == 0:
			claim(not any(block), "water: no rate, no slots")
			continue
		for i in range(WATER_SLOTS):
			top, bottom, pad, sp = struct.unpack_from("<BBHI", block, 8 * i)
			claim(1 <= bottom <= top <= 100 and pad == 0, "water slots: highest level, lowest level, two zero bytes")
			claim(sp in valid_species, "water slots: a species id with a species record")
	claim(u32s(m, WATER["unused (rock smash)"], 1)[0] == 0, "the block at 0xF8 is never used")


def grass_levels(m):
	"""The set of grass slot levels of a record, or None if it is too short."""
	if len(m) < 4 + 8 * GRASS_SLOTS:
		return None
	return {lv for lv, _ in (u32s(m, 4 + 8 * i, 2) for i in range(GRASS_SLOTS))}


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

	species = Narc(rom.file(ids[SPECIES]))
	# Record 0 is empty and so are the forms past the last species; tables name species 1-493 only.
	valid_species = {i for i in range(1, 494) if any(species.member(i))}
	claim(len(valid_species) == 493, "species records 1-493 are not empty")
	counts = {}
	for path in ARCHIVES:
		a = Narc(rom.file(ids[path]))
		counts[path] = a.count
		for i in range(a.count):
			check_record(a.member(i), valid_species, claim)
	claim(len(set(counts.values())) == 1, "the three archives have as many records")

	# Zones: the header table in the ARM9 code.
	h = rom.header
	arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
	base = ZONE_TABLE - h.arm9[2]
	tables = counts[ARCHIVES[0]]
	limits = {0x00: ("B", 75), 0x02: ("H", Narc(rom.file(ids["fielddata/mapmatrix/map_matrix.narc"])).count),
	          0x04: ("H", Narc(rom.file(ids["fielddata/script/scr_seq.narc"])).count),
	          0x06: ("H", Narc(rom.file(ids["fielddata/script/scr_seq.narc"])).count),
	          0x08: ("H", Narc(rom.file(ids["msgdata/pl_msg.narc"])).count),
	          0x10: ("H", Narc(rom.file(ids["fielddata/eventdata/zone_event.narc"])).count)}
	used = collections.Counter()
	events = set()
	zone_tables = {}
	for z in range(ZONES):
		rec = arm9[base + ZONE_SIZE * z:base + ZONE_SIZE * (z + 1)]
		for offset, (fmt, limit) in limits.items():
			claim(struct.unpack_from("<" + fmt, rec, offset)[0] < limit, f"zone field {offset:#04x} indexes its archive")
		table = struct.unpack_from("<H", rec, 0x0E)[0]
		zone_tables[z] = table
		claim(table < tables or table == NO_TABLE, "zone field 0x0E is an encounter record or FFFF")
		if table != NO_TABLE:
			used[table] += 1
		events.add(struct.unpack_from("<H", rec, 0x10)[0])
	after = arm9[base + ZONE_SIZE * ZONES:base + ZONE_SIZE * (ZONES + 1)]
	claim(any(struct.unpack_from("<" + fmt, after, offset)[0] >= limit for offset, (fmt, limit) in limits.items()),
	      "the 24 bytes after the last zone break the zone field limits")
	claim(max(used.values()) == 1, "no encounter record serves two zones")
	claim(len(events) == limits[0x10][1], "every event file is some zone's")
	# For G4: the first grass route.
	first_route = zone_tables.get(FIRST_ROUTE_ZONE)
	claim(first_route == FIRST_ROUTE_RECORD, f"zone {FIRST_ROUTE_ZONE} names record {FIRST_ROUTE_RECORD}")
	platinum = Narc(rom.file(ids[ARCHIVES[0]]))
	route_lines = [f"  zone {FIRST_ROUTE_ZONE} names record {first_route}"]
	for record, want in ((FIRST_ROUTE_RECORD, FIRST_ROUTE_LEVELS), (NEXT_ROUTE_RECORD, NEXT_ROUTE_LEVELS)):
		got = grass_levels(platinum.member(record)) if record < platinum.count else None
		claim(got == want, f"record {record}: grass levels {min(want)}-{max(want)}, each used")
		route_lines.append(f"  record {record} grass levels: {sorted(got) if got else None}")
	unused = sorted(set(range(tables)) - set(used))
	print(f"{len(ARCHIVES)} archives of {tables} records; {ZONES} zones, {sum(used.values())} with an encounter record")
	print(f"  records no zone names: {', '.join(map(str, unused))}")
	print("\n".join(route_lines))
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
