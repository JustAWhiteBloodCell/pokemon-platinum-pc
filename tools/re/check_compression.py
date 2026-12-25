#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/archives.md (Compression): decode every LZ10 instance among the ROM's files and
archive members and verify sizes. Usage: check_compression.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import LZ10, NITRO_BOM, NARC_MAGIC, Narc, Rom, lz10_member


# archives.md, Compression: archives that mix compressed and plain members, and those that do so within one kind
MIXED_ARCHIVES = 30
MIXED_IN_KIND = 8

def nitro_header_size(b):
	"""The size field of the common 16-byte header that the decoded files carry, or None if there is no such header."""
	if len(b) < 16:
		return None
	magic, bom, _, size, header_size, _ = struct.unpack_from("<4sHHIHH", b, 0)
	if not all(0x30 <= c < 0x5B for c in magic) or bom != NITRO_BOM or header_size != 16:
		return None
	return size


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	seen, bad = collections.Counter(), collections.Counter()
	kinds, candidates, packed, unpacked = collections.Counter(), 0, 0, 0

	def claim(ok, what):
		seen[what] += 1
		if not ok:
			bad[what] += 1

	for i in range(len(rom.files)):
		f = rom.file(i)
		claim(lz10_member(f) is None, "no file of the file system is LZ10 as a whole")
	archives = [rom.file(i) for i in range(len(rom.files)) if rom.file(i)[:4] == NARC_MAGIC]
	mixed, mixed_in_kind = 0, 0
	while archives:
		a = Narc(archives.pop())
		packed_kinds, plain_kinds, plain = set(), set(), 0
		for k in range(a.count):
			m = a.member(k)
			if m[:4] == NARC_MAGIC:
				archives.append(m)
				continue
			out = lz10_member(m)
			if out is None and m:
				plain += 1
				if nitro_header_size(m) is not None:
					plain_kinds.add(m[:4])
			if not m or m[0] != LZ10:
				continue
			candidates += 1
			if out is None:
				continue
			packed_kinds.add(out[:4])
			claim(len(out) == int.from_bytes(m[1:4], "little"), "decoded size is the declared size")
			claim(nitro_header_size(out) == len(out), "decoded data is one file with a 16-byte header giving its size")
			claim(nitro_header_size(m) is None, "an LZ10 member never also reads as an uncompressed file")
			kinds[out[:4][::-1].decode("latin1")] += 1
			packed += len(m)
			unpacked += len(out)
		mixed += bool(packed_kinds) and plain > 0
		mixed_in_kind += bool(packed_kinds & plain_kinds)
	claim(mixed == MIXED_ARCHIVES, f"{MIXED_ARCHIVES} archives mix compressed and plain members (found {mixed})")
	claim(mixed_in_kind == MIXED_IN_KIND, f"{MIXED_IN_KIND} of them mix within one kind (found {mixed_in_kind})")
	n = sum(kinds.values())
	print(f"{candidates} archive members start with 0x10; {n} are LZ10 by the rule, {packed} bytes to {unpacked}")
	print("  decoded kinds (magic read backwards): " + ", ".join(f"{k} {v}" for k, v in kinds.most_common()))
	for what, c in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {c - bad[what]} of {c}")
	return 1 if bad or not n else 0


if __name__ == "__main__":
	sys.exit(main())
