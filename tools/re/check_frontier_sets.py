#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/frontier-sets.md.

The Battle Frontier's trainers (battle/b_pl_tower/pl_btdtr.narc) and Pokémon sets (pl_btdpm.narc, and the Hall's
battle/b_pl_stage/pl_bsdpm.narc), read the way src/formats/frontier_sets.cpp reads them.

Prints ids and counts only, never the data. Usage: check_frontier_sets.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import Narc, Rom

TRAINERS = "battle/b_pl_tower/pl_btdtr.narc"
SETS = {"battle/b_pl_tower/pl_btdpm.narc": 951, "battle/b_pl_stage/pl_bsdpm.narc": 478}
TOWER_SETS = "battle/b_pl_tower/pl_btdpm.narc"
TRAINER_COUNT, SET_BYTES, SPECIES_BITS, NATURES, LAST_SPECIES = 315, 16, 11, 25, 493
PARTNER_CLASSES = {300: 90, 301: 94, 302: 91, 303: 92, 304: 93}
BRAIN_CLASSES = {305: 97, 306: 97, 307: 99, 308: 99, 309: 100, 310: 100, 311: 101, 312: 101, 313: 102, 314: 102}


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

	forms = collections.Counter()
	for path, count in SETS.items():
		narc = Narc(rom.file(ids[path]))
		claim(narc.count == count, f"{path} has {count} sets")
		for i in range(narc.count):
			m = narc.member(i)
			claim(len(m) == SET_BYTES, "each set is 16 bytes")
			if len(m) != SET_BYTES:
				continue
			species, form = struct.unpack_from("<H", m, 0)[0], struct.unpack_from("<H", m, 0xE)[0]
			if i == 0:
				claim(not any(m), "set 0 is all zero")
				continue
			claim(1 <= species & (1 << SPECIES_BITS) - 1 <= LAST_SPECIES and species >> SPECIES_BITS == 0,
			      "a set's species is 1-493 in the low 11 bits of + 0, the rest 0")
			claim(m[0xB] < NATURES, "a set's nature (+ 0xB) is below 25")
			claim(form < 32, "a set's + 0xE (the form) is below 32")
			forms[path] += form != 0

	claim(forms[TOWER_SETS] == 0 and forms["battle/b_pl_stage/pl_bsdpm.narc"] == 2,
	      "only two sets, both the Hall's, have a form other than 0")
	tower_sets = Narc(rom.file(ids[TOWER_SETS])).count
	narc = Narc(rom.file(ids[TRAINERS]))
	claim(narc.count == TRAINER_COUNT, "pl_btdtr.narc has 315 trainers")
	sizes = collections.Counter()
	for i in range(narc.count):
		m = narc.member(i)
		ok = len(m) >= 4 and len(m) >= 4 + 2 * struct.unpack_from("<H", m, 2)[0]
		claim(ok, "each trainer is u16 class, u16 n and n u16 set ids")
		if not ok:
			continue
		cls, n = struct.unpack_from("<HH", m, 0)
		rest = m[4 + 2 * n:]
		claim(len(rest) in (0, 2) and not any(rest), "after the set ids: nothing, or two zero bytes")
		claim(all(1 <= s < tower_sets for s in struct.unpack_from(f"<{n}H", m, 4)),
		      "each set id is 1-950, a set of pl_btdpm.narc")
		claim(n > 0 or i in (307, 308, 309, 310), "only trainers 307-310 have no sets")
		if i in PARTNER_CLASSES:
			claim(cls == PARTNER_CLASSES[i], "trainers 300-304 have classes 90, 94, 91, 92, 93")
		if i in BRAIN_CLASSES:
			claim(cls == BRAIN_CLASSES[i], "trainers 305-314 have the brains' classes (97, 99, 100, 101, 102 in pairs)")
		sizes[n] += 1
	print(f"sets a trainer: {min(sizes)} to {max(sizes)}")
	for what in seen:
		print(f"{'ok  ' if not bad[what] else 'FAIL'} {what}: {seen[what] - bad[what]} of {seen[what]}")
	return 1 if any(bad.values()) else 0


if __name__ == "__main__":
	sys.exit(main())
