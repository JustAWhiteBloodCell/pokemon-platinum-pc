#!/usr/bin/env python3
"""Describe every file of a ROM by structure, for picking RE targets (docs/re/files.md). Prints one line a file: id,
path, size, and for an archive its member count and what the members look like. Prints to the terminal only: its output
names the ROM's files and must not be committed. Usage: survey_files.py ROM.nds [path prefix]"""
import collections
import pathlib
import struct
import sys

from ndsfs import NARC_MAGIC, NITRO_BOM, Narc, Rom, lz10_member


def kind(b):
	"""A short structural label: the four-byte tag as stored when the data has the common header (byte order mark FF FE
	and its own size; '?' when the size field disagrees), 'tag' for other data that starts with four letters or digits."""
	if not b:
		return "empty"
	if b[:4] == NARC_MAGIC:
		return "NARC"
	if len(b) >= 16:
		magic, bom, _, size = struct.unpack_from("<4sHHI", b, 0)
		if bom == NITRO_BOM and all(0x30 <= c < 0x5B for c in magic):
			return magic.decode() + ("" if size == len(b) else "?")
	if len(b) >= 4 and all(0x30 <= c < 0x5B or 0x61 <= c < 0x7B or c == 0x20 for c in b[:4]):
		return "tag " + b[:4].decode()
	return "raw"


def describe_archive(f):
	a = Narc(f)
	kinds, sizes = collections.Counter(), collections.Counter()
	for i in range(a.count):
		m = a.member(i)
		out = lz10_member(m)
		k = kind(out) + "(lz)" if out is not None else kind(m)
		kinds[k] += 1
		sizes[len(m)] += k == "raw" or k.startswith("tag")
	# A leading tag counts only when most members share it; otherwise it is chance bytes of raw data.
	for k in [k for k in kinds if k.startswith("tag") and kinds[k] * 2 <= a.count]:
		kinds["raw"] += kinds.pop(k)
	sizes = +sizes
	text = f"{a.count} members: " + ", ".join(f"{k} {n}" for k, n in kinds.most_common())
	if sizes:
		common, n = sizes.most_common(1)[0]
		text += f"; raw sizes {min(sizes)}-{max(sizes)}" + (f", {n} of {common}" if n > 1 else "")
	return text


def main():
	if len(sys.argv) not in (2, 3):
		print(__doc__)
		return 2
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	prefix = sys.argv[2] if len(sys.argv) == 3 else ""
	for i in range(len(rom.files)):
		path = rom.names.get(i, f"(overlay {i})")
		if not path.startswith(prefix):
			continue
		f = rom.file(i)
		k = kind(f)
		print(f"{i:4} {path:60} {len(f):9}  {describe_archive(f) if k == 'NARC' else k}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
