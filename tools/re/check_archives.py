#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/archives.md against every NARC archive in a ROM image, including
archives found as members of other archives. Usage: check_archives.py ROM.nds"""
import collections
import pathlib
import struct
import sys

from ndsfs import BOM, NARC_MAGIC, NITRO_BOM, Malformed, Narc, Rom, u16

EMPTY_MEMBERS = 665
ARCHIVES_WITH_EMPTY_MEMBERS = 5
ARCHIVE_SUFFIX = ".narc"
OTHER_ARCHIVE_SUFFIX = ".arc"
ARCHIVES_NAMED_OTHERWISE = 1
NON_ARCHIVES_NAMED_NARC = 1
TAGGED_HEADER_SIZE = 16


def align4(n):
	return (n + 3) & ~3


def tagged(m):
	"""True when a member starts with a tag of capitals and digits and gives a 16-byte header size."""
	return len(m) >= 16 and all(0x30 <= c < 0x5B for c in m[:4]) and u16(m, 0x0C) == TAGGED_HEADER_SIZE


def check(f, claim):
	"""Checks one archive; returns its members that are archives themselves, and its number of empty members."""
	try:
		a = Narc(f)
	except Malformed as e:
		claim(False, f"parses ({e})")
		return [], 0
	claim(True, "parses")
	claim(a.bom == BOM and a.version == 0x0100, "BOM FFFE, version 0100")
	claim(a.size == len(f), "size field is the file size")
	claim(a.header_size == 16 and a.chunk_count == 3, "16-byte header, three chunks")
	claim(a.end == len(f), "chunks end at the end of the file")
	_, at, at_size = a.chunks[0]
	claim(at_size == 12 + 8 * a.count and a.reserved == 0, "BTAF: count, zero, 8 bytes a member, nothing more")
	claim(a.names == bytes.fromhex("0400000000000100"), "BTNF holds one empty root directory: no names")
	pos = 0
	nested = []
	for i, (s, e) in enumerate(a.entries):
		claim(s == align4(pos), "each member starts at the previous end rounded up to 4")
		claim(set(f[a.image_start + pos:a.image_start + s]) <= {0xFF}, "padding between members is 0xFF")
		pos = e
		m = a.member(i)
		if m[:4] == NARC_MAGIC:
			nested.append(m)
			continue
		if tagged(m):
			claim(u16(m, 4) == NITRO_BOM, "a non-archive member with a tag and a 16-byte header stores FF FE, not FE FF")
		if len(m) >= 16 and struct.unpack_from("<H", m, 4)[0] == NITRO_BOM and all(0x30 <= c < 0x5B for c in m[:4]):
			claim(struct.unpack_from("<I", m, 8)[0] == len(m), "a tagged member's size field is the member's size")
	claim(a.image_size == align4(pos), "image ends at the last member rounded up to 4")
	claim(set(f[a.image_start + pos:a.image_start + a.image_size]) <= {0xFF}, "image padding is 0xFF")
	return nested, sum(1 for s, e in a.entries if s == e)


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	seen, bad = collections.Counter(), collections.Counter()

	def claim(ok, what):
		seen[what] += 1
		if not ok:
			bad[what] += 1

	ids = [i for i in range(len(rom.files)) if rom.file(i)[:4] == NARC_MAGIC]
	other_names = [i for i in ids if not rom.names.get(i, "").endswith(ARCHIVE_SUFFIX)]
	other_ok = all(rom.names.get(i, "").endswith(OTHER_ARCHIVE_SUFFIX) for i in other_names)
	claim(len(other_names) == ARCHIVES_NAMED_OTHERWISE and other_ok,
		f"{ARCHIVES_NAMED_OTHERWISE} archive file named {OTHER_ARCHIVE_SUFFIX}, the rest {ARCHIVE_SUFFIX} (found ids {other_names})")
	not_archives = [i for i in range(len(rom.files)) if rom.names.get(i, "").endswith(ARCHIVE_SUFFIX) and i not in ids]
	claim(len(not_archives) == NON_ARCHIVES_NAMED_NARC,
		f"{NON_ARCHIVES_NAMED_NARC} file named {ARCHIVE_SUFFIX} is not an archive (found ids {not_archives})")
	pending = [rom.file(i) for i in ids]
	top, archives, members, empty, with_empty = len(pending), 0, 0, 0, 0
	while pending:
		f = pending.pop()
		archives += 1
		members += u16(f, 0x18) if len(f) >= 0x1A else 0
		nested, n = check(f, claim)
		pending += nested
		empty += n
		with_empty += n > 0
	claim(empty == EMPTY_MEMBERS and with_empty == ARCHIVES_WITH_EMPTY_MEMBERS,
		f"{EMPTY_MEMBERS} empty members, in {ARCHIVES_WITH_EMPTY_MEMBERS} archives (found {empty} in {with_empty})")
	print(f"{archives} archives ({top} files, {archives - top} inside archives), {members} members")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad or not archives else 0


if __name__ == "__main__":
	sys.exit(main())
