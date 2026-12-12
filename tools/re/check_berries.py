#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/design/berries.md about the berries' growth data
(itemtool/itemdata/nuts_data.narc). Prints counts only, never the data.
Usage: check_berries.py ROM.nds"""
import collections
import pathlib
import sys

from ndsfs import Narc, Rom

GROWTH = "itemtool/itemdata/nuts_data.narc"
BERRIES, MEMBER = 64, 12
YIELD, HOURS, DRYING = 3, 4, 5
MOST_MOISTURE = 100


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

	narc = Narc(rom.file(ids[GROWTH]))
	claim(narc.count == BERRIES, "archive: 64 members, berry index - 1")
	for n in range(narc.count):
		m = narc.member(n)
		claim(len(m) == MEMBER, "member: 12 bytes")
		if len(m) != MEMBER:
			continue
		claim(m[HOURS] > 0, "member: +4 the hours a stage lasts, not 0")
		claim(m[DRYING] <= MOST_MOISTURE, "member: +5 the moisture lost an hour, at most 100")
		claim(m[YIELD] > 0, "member: +3 the yield factor, not 0")
	for what in seen:
		print(f"{'FAIL' if bad[what] else 'ok  '} {what}: {seen[what] - bad[what]}/{seen[what]}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
