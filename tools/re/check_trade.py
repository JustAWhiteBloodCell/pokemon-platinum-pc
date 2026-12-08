#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/trade.md about the in-game trades' records
(fielddata/pokemon_trade/fld_trade.narc) and their names in message bank 370. Prints counts only, never the data.
Usage: check_trade.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from check_text import read_bank
from ndsfs import Narc, Rom

TRADES = "fielddata/pokemon_trade/fld_trade.narc"
MESSAGES, BANK, NAME_OFFSET = "msgdata/pl_msg.narc", 370, 4
RECORD, COUNT = 80, 4
LAST_SPECIES, ITEMS = 493, 468
LANGUAGES = {1, 2, 3, 4, 5, 7, 8}
SHINY_BELOW = 8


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

	narc = Narc(rom.file(ids[TRADES]))
	names = read_bank(Narc(rom.file(ids[MESSAGES])).member(BANK))[1]
	claim(narc.count == COUNT, "archive: four records, command 550's numbers 0-3")
	for n in range(narc.count):
		m = narc.member(n)
		claim(len(m) == RECORD, "record: 80 bytes, 20 u32")
		if len(m) != RECORD:
			continue
		w = struct.unpack("<20I", m)
		claim(1 <= w[0] <= LAST_SPECIES and 1 <= w[19] <= LAST_SPECIES, "record: +0 and +0x4C are species")
		claim(all(v <= 31 for v in w[1:7]), "record: +4-0x18 six IVs, 0-31")
		claim(all(v <= 255 for v in w[9:14]), "record: +0x24-0x34 five contest values, a byte each")
		claim(0 < w[15] < ITEMS, "record: +0x3C an item")
		claim(w[16] in (0, 1), "record: +0x40 the trainer's gender, 0 or 1")
		claim(w[18] in LANGUAGES, "record: +0x48 a language")
		pid, tid = w[14], w[8]
		claim((tid & 0xFFFF ^ tid >> 16 ^ pid & 0xFFFF ^ pid >> 16) >= SHINY_BELOW, "record: personality and id not shiny")
		claim(n + NAME_OFFSET < len(names) and len(names[n]) > 1 and len(names[n + NAME_OFFSET]) > 1,
		      "bank 370: the nickname at n and the trainer's name at n + 4")
	for what in seen:
		print(f"{'FAIL' if bad[what] else 'ok  '} {what}: {seen[what] - bad[what]}/{seen[what]}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
