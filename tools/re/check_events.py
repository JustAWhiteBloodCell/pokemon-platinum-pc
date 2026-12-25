#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/events.md: every zone's event file, where each event stands, where
warps lead, and that every script number an event or a level script names is an entry of a script file.
Prints ids and counts only, never the data. Usage: check_events.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from check_game_scripts import SCRIPTS, Script, level_script, source_tables
from check_maps import read_matrix
from ndsfs import Narc, Rom

EVENTS = "fielddata/eventdata/zone_event.narc"
MATRICES = "fielddata/mapmatrix/map_matrix.narc"
ZONE_TABLE, ZONES, ZONE_SIZE = 0x020E601C, 593, 24
SECTIONS = (("signs", 20), ("people", 32), ("warps", 12), ("triggers", 16))
NONE = 0xFFFF
BLOCK = 32
# A warp whose target zone is this goes somewhere the event file does not say (6 warps).
WARP_ELSEWHERE = 0xFFF
# The one sign whose script number names no entry: zone 45, number 45, past its file's 22 entries.
DANGLING = {(45, "signs", 45)}
# Each word's range, both ends met in the ROM: offset in the record, least value, greatest value.
PEOPLE_RANGES = ((0, 0, 50), (2, 1, 262), (4, 0, 54), (6, 0, 7), (8, 0, 1339), (14, 0, 117), (16, 0, 6),
                 (20, 0, 13), (22, 0, 10), (30, 0, 30))
TRIGGER_RANGES = ((12, 0, 12),)


def read_events(m):
	"""The four sections as lists of records, every byte used, or raise ValueError."""
	o, out = 0, {}
	for name, size in SECTIONS:
		if o + 4 > len(m):
			raise ValueError("count past the end")
		n = struct.unpack_from("<I", m, o)[0]
		o += 4
		if o + n * size > len(m):
			raise ValueError("records past the end")
		out[name] = [m[o + size * k:o + size * (k + 1)] for k in range(n)]
		o += n * size
	if o != len(m):
		raise ValueError("bytes after the last section")
	return out


def resolve(number, zone_file, ranges):
	for first, file, _ in ranges:
		if number >= first:
			return file, number - first
	return (zone_file, number - 1) if number >= 1 else (402, 0)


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

	events, matrices, scripts = (Narc(rom.file(ids[p])) for p in (EVENTS, MATRICES, SCRIPTS))
	lengths, modes, ranges = source_tables()
	entry_counts = {}

	def entries(file):
		if file not in entry_counts:
			try:
				entry_counts[file] = len(Script(scripts.member(file), lengths, modes).entries)
			except ValueError:
				entry_counts[file] = 0
		return entry_counts[file]

	files = []
	for i in range(events.count):
		try:
			files.append(read_events(events.member(i)))
			claim(True, "event files: four sections, each a count and records of 20, 32, 12 and 16 bytes")
		except ValueError:
			files.append(None)
			claim(False, "event files: four sections, each a count and records of 20, 32, 12 and 16 bytes")
	spans = {}

	def in_range(section, r, word_ranges):
		for offset, lo, hi in word_ranges:
			v = struct.unpack_from("<H", r, offset)[0]
			claim(lo <= v <= hi, f"{section}: word {offset} is {lo}-{hi}")
			least, most = spans.get((section, offset), (v, v))
			spans[section, offset] = (min(least, v), max(most, v))

	for f in files:
		if f is None:
			continue
		for r in f["signs"]:
			claim(struct.unpack_from("<H", r, 6)[0] == 0 and r[10:16] == bytes(6) and r[18:] == b"\0\0",
			      "signs: words 6, 10-15 and 18 zero")
			claim(struct.unpack_from("<H", r, 2)[0] <= 2 and struct.unpack_from("<H", r, 16)[0] <= 5,
			      "signs: word 2 is 0-2, word 16 is 0-5")
		for r in f["people"]:
			claim(r[18:20] == b"\0\0" and r[28:30] == b"\0\0", "people: words 18 and 28 zero")
			claim(struct.unpack_from("<H", r, 12)[0] <= 3, "people: word 12 is 0-3")
			in_range("people", r, PEOPLE_RANGES)
		for r in f["warps"]:
			claim(r[8:] == bytes(4), "warps: the last 4 bytes zero")
		for r in f["triggers"]:
			var = struct.unpack_from("<H", r, 14)[0]
			claim(0x4000 <= var < 0x8000, "triggers: word 14 is a saved variable, 0x4000-0x7FFF")
			claim(r[10:12] == b"\0\0" and all(struct.unpack_from("<H", r, k)[0] >= 1 for k in (6, 8)),
			      "triggers: word 10 zero, width and depth at least 1")
			in_range("triggers", r, TRIGGER_RANGES)
	ends_unmet = []
	for section, word_ranges in (("people", PEOPLE_RANGES), ("triggers", TRIGGER_RANGES)):
		for offset, lo, hi in word_ranges:
			met = spans.get((section, offset)) == (lo, hi)
			claim(met, "people and triggers: each range's least and greatest values are met")
			if not met:
				ends_unmet.append(f"{section} word {offset} is {lo}-{hi}, seen {spans.get((section, offset))}")

	h = rom.header
	arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
	base = ZONE_TABLE - h.arm9[2]
	counts, unresolved = collections.Counter(), set()
	used_files = set()
	for z in range(ZONES):
		rec = arm9[base + ZONE_SIZE * z:base + ZONE_SIZE * (z + 1)]
		matrix, zone_file, level_file, event_file = (struct.unpack_from("<H", rec, k)[0] for k in (2, 4, 6, 0x10))
		used_files.add(event_file)
		f = files[event_file]
		if f is None:
			continue
		w, gh, _, _, _ = read_matrix(matrices.member(matrix))
		width, depth = w * BLOCK, gh * BLOCK
		for r in f["signs"]:
			x, y = struct.unpack_from("<II", r, 4)
			claim(x < width and y < depth, "signs stand inside the zone's grid (tiles)")
		for r in f["people"]:
			x, y = struct.unpack_from("<HH", r, 24)
			claim(x < width and y < depth, "people stand inside the zone's grid (tiles)")
		for r in f["warps"]:
			x, y, target, index = struct.unpack_from("<4H", r)
			claim(x < width and y < depth, "warps stand inside the zone's grid (tiles)")
			if target == WARP_ELSEWHERE:
				counts["warps to elsewhere"] += 1
				continue
			claim(target < ZONES, "warps: a target zone, or FFF")
			if target < ZONES:
				te = struct.unpack_from("<H", arm9, base + ZONE_SIZE * target + 0x10)[0]
				tf = files[te]
				claim(tf is not None and index < len(tf["warps"]), "warps: word 6 is a warp of the target zone")
		for r in f["triggers"]:
			x, y, tw, td = struct.unpack_from("<4H", r, 2)
			claim(x + tw <= width and y + td <= depth, "triggers lie inside the zone's grid (tiles)")
		named = [("signs", struct.unpack_from("<H", r, 0)[0]) for r in f["signs"]]
		named += [("people", struct.unpack_from("<H", r, 10)[0]) for r in f["people"]]
		named += [("triggers", struct.unpack_from("<H", r, 0)[0]) for r in f["triggers"]]
		try:
			kinds, tables = level_script(scripts.member(level_file))
			named += [("level scripts", v) for k, v, _ in kinds if k != 1]
			named += [("level script rows", row[2]) for rows in tables for row in rows]
			claim(all(0x4000 <= row[0] < 0x8000 for rows in tables for row in rows),
			      "level script rows: the variable is a saved variable, 0x4000-0x7FFF")
		except ValueError:
			claim(False, "zones' level scripts read")
		for kind, number in named:
			if kind == "people" and number in (0, NONE):
				counts["people without a script"] += 1
				continue
			file, entry = resolve(number, zone_file, ranges)
			ok = entry < entries(file)
			if not ok:
				unresolved.add((z, kind, number))
			counts["script numbers"] += 1
		counts["zones"] += 1
	# A person with no script (0xFFFF) stands for one of the zone word 8 names (field-movement.md, A script's walk over a
	# border).
	zone_people = {}
	for z in range(ZONES):
		f = files[struct.unpack_from("<H", arm9, base + ZONE_SIZE * z + 0x10)[0]]
		zone_people[z] = [struct.unpack("<16H", r) for r in f["people"]] if f else []
	same_tile = 0
	for z, listed in zone_people.items():
		for p in listed:
			if p[5] != NONE:
				continue
			real = [q for q in zone_people.get(p[4], []) if q[0] == p[0] and q[5] != NONE]
			claim(p[4] != z and len(real) == 1 and real[0][4] == 0,
			      "people with script FFFF: word 8 is another zone, with one person of their id, whose flag is 0")
			same_tile += len(real) == 1 and real[0][12:14] == p[12:14]
	claim(unresolved == DANGLING, "script numbers: every one names an entry of its file, but one sign of zone 45")
	claim(used_files == set(range(events.count)), "every event file is some zone's")
	totals = {name: sum(len(f[name]) for f in files if f) for name, _ in SECTIONS}
	print(f"{events.count} event files: " + ", ".join(f"{n} {k}" for k, n in totals.items()) +
	      f"; {counts['script numbers']} script numbers resolved; {counts['people without a script']} people without "
	      f"a script; {counts['warps to elsewhere']} warps to FFF")
	print(f"  {same_tile} people with script FFFF stand on the tile of the one they stand for")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	for line in ends_unmet:
		print(f"      {line}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
