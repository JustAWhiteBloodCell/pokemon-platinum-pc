#!/usr/bin/env python3
"""Check every claim marked confirmed in docs/re/rom.md against a ROM image: header, CRCs, the layout of the image,
the file name and allocation tables, the ARM9 overlay table and the banner. Usage: check_rom.py ROM.nds"""
import collections
import pathlib
import sys

from ndsfs import HEADER_SIZE, NITRO_FOOTER_MAGIC, Malformed, Rom, crc16, u16, u32

ALIGN = 0x200
BANNER_SIZES = {1: 0x840, 2: 0x940, 3: 0xA40}
# Bytes 0x200-0x3FFF are zero except these two windows; their purpose is not known (rom.md).
HEADER_WINDOWS = ((0x378, 0x3A0), (0xF80, 0x1000))
ROOT_DIR_ID = 0xF000
MAX_DIR_DEPTH = 4  # levels below the root (rom.md, File name table)
OVERLAY_ADDRESSES = 21  # distinct RAM load addresses (rom.md, ARM9 overlays)
OVERLAYS_AT_COMMON_ADDRESS = 36  # overlays at the most common load address


def check(data, seen, bad):
	def claim(ok, what):
		seen[what] += 1
		if not ok:
			bad[what] += 1
		return ok

	rom = Rom(data)
	h = rom.header
	claim((h.game_code, h.version) == (b"CPUE", 0), "game code CPUE, version 0")
	claim(len(data) == 0x20000 << h.capacity_shift, "capacity byte gives the image size")
	claim(h.header_size == 0x4000, "word 0x84 is 0x4000")
	claim(crc16(h.raw[:0x15E]) == h.header_crc, "header CRC at 0x15E over 0x000-0x15D")
	claim(crc16(h.raw[0xC0:0x15C]) == h.logo_crc, "logo CRC at 0x15C over 0x0C0-0x15B")
	claim(not any(h.raw[0x160:0x1BF]) and not any(h.raw[0x1C0:]), "header 0x160-0x1FF zero but 0x1BF")

	# Layout: every byte up to the used size is in exactly one region or is padding.
	a9o, _, a9ram, a9size = h.arm9
	a7o, _, _, a7size = h.arm7
	banner_version = u16(data, h.banner)
	regions = [("header", 0, HEADER_SIZE), ("arm9", a9o, a9o + a9size), ("arm9 footer", a9o + a9size, a9o + a9size + 12),
	           ("arm7", a7o, a7o + a7size), ("fnt", *range_of(h.fnt)), ("fat", *range_of(h.fat)),
	           ("ovt9", *range_of(h.ovt9)), ("banner", h.banner, h.banner + BANNER_SIZES.get(banner_version, 0))]
	regions += [(f"file {i}", s, e) for i, (s, e) in enumerate(rom.files)]
	regions.sort(key=lambda r: (r[1], r[2]))
	claim(h.ovt7 == (0, 0), "no ARM7 overlays")
	pos = 0
	for name, s, e in regions:
		if name != "arm9 footer":
			claim(s % ALIGN == 0, "regions start at multiples of 0x200")
		claim(s >= pos, "regions do not overlap")
		gap = data[pos:s]
		if name == "arm9":
			windows = b"".join(data[a:b] for a, b in HEADER_WINDOWS)
			rest = bytearray(gap)
			for a, b in HEADER_WINDOWS:
				rest[a - pos:b - pos] = bytes(b - a)
			claim(not any(rest) and all(windows[i:i + 8] != bytes(8) for i in range(0, len(windows), 8)),
			      "0x200-0x3FFF zero outside two windows of data")
		else:
			claim(set(gap) <= {0xFF} and len(gap) < ALIGN, "gaps between regions are 0xFF padding to 0x200")
		pos = max(pos, e)
	claim(pos == h.used, "last region ends at the used size, word 0x80")
	claim(set(data[h.used:]) <= {0xFF}, "image past the used size is 0xFF")

	# ARM9: the 12 bytes after it, and the module parameters they point to.
	foot = a9o + a9size
	claim(u32(data, foot) == NITRO_FOOTER_MAGIC and u32(data, foot + 8) == 0, "ARM9 footer: magic, offset, zero")
	params = a9o + u32(data, foot + 4)
	claim(params + 32 <= foot and u32(data, params + 28) == NITRO_FOOTER_MAGIC, "module parameters end with the magic")
	claim(u32(data, params + 20) == 0, "ARM9 is not compressed (parameter word 5 is zero)")
	claim(a9ram <= u32(data, params) <= u32(data, params + 4) <= a9ram + a9size, "parameter words 0-1 lie in the ARM9 image")

	# File name table.
	fnt = data[h.fnt[0]:h.fnt[0] + h.fnt[1]]
	claim(u16(fnt, 6) == len(rom.dirs), "word 6 of the root entry is the directory count")
	subs = sorted((d[3], d[4]) for d in rom.dirs.values())
	claim(subs[0][0] == 8 * len(rom.dirs), "name lists start right after the directory entries")
	claim(all(a[1] == b[0] for a, b in zip(subs, subs[1:])), "name lists are contiguous")
	claim(set(fnt[subs[-1][1]:]) <= {0xFF} and len(fnt) - subs[-1][1] < 4, "FNT ends with the last list, padded")
	named = sorted(rom.names)
	claim(named == list(range(named[0], len(rom.files))), "named files are one run ending at the last FAT entry")
	claim(named[0] == len(rom.overlays), "unnamed files are exactly the overlays")
	claim(sorted(rom.dirs) == list(range(len(rom.dirs))), "every directory is reached once from the root")
	for index, (_, parent, *_) in rom.dirs.items():
		if parent is not None:
			claim(u16(fnt, 8 * index + 6) == ROOT_DIR_ID + parent, "each directory names its true parent")
	claim(dir_depth(rom) <= MAX_DIR_DEPTH, f"directories at most {MAX_DIR_DEPTH} levels below the root")

	# Overlays.
	for i, ov in enumerate(rom.overlays):
		s, e = rom.files[ov.file_id] if ov.file_id < len(rom.files) else (0, -1)
		claim(ov.id == i, "overlay id is its index")
		claim(ov.file_id == i, "overlay file id is its index")
		claim(e - s == ov.ram_size, "overlay file size is its RAM size")
		claim(not ov.compressed and ov.compressed_size == 0, "overlays are not compressed (word 7 is zero)")
		claim(ov.ram <= ov.sinit_start <= ov.sinit_end <= ov.ram + ov.ram_size and (ov.sinit_end - ov.sinit_start) % 4 == 0,
		      "static initializer list lies in the overlay, whole words")
		claim(ov.ram % 32 == 0 and ov.ram_size % 32 == 0 and ov.bss_size % 32 == 0, "overlay address and sizes are multiples of 32")

	addresses = collections.Counter(ov.ram for ov in rom.overlays)
	claim(len(addresses) == OVERLAY_ADDRESSES, f"overlays have {OVERLAY_ADDRESSES} load addresses")
	claim(max(addresses.values(), default=0) == OVERLAYS_AT_COMMON_ADDRESS,
	      f"{OVERLAYS_AT_COMMON_ADDRESS} overlays share the most common load address")

	# Banner.
	claim(banner_version == 1, "banner version 1")
	claim(crc16(data[h.banner + 0x20:h.banner + 0x840]) == u16(data, h.banner + 2), "banner CRC at +2 over 0x20-0x83F")
	return rom


def dir_depth(rom):
	"""Levels below the root of the deepest directory; a directory's path ends with one slash a level."""
	return max(path.count("/") for path, *_ in rom.dirs.values())


def range_of(pair):
	return pair[0], pair[0] + pair[1]


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	data = pathlib.Path(sys.argv[1]).read_bytes()
	seen, bad = collections.Counter(), collections.Counter()
	try:
		rom = check(data, seen, bad)
	except Malformed as e:
		print(f"malformed: {e}")
		return 1
	print(f"{len(rom.files)} files ({len(rom.names)} named, {len(rom.overlays)} overlays), {len(rom.dirs)} directories")
	addresses = collections.Counter(ov.ram for ov in rom.overlays)
	print(f"deepest directory {dir_depth(rom)} levels below the root; {len(addresses)} overlay load addresses, "
	      f"at most {max(addresses.values(), default=0)} overlays at one")
	for what, n in seen.items():
		print(f"  {'ok ' if not bad[what] else 'BAD'} {what}: {n - bad[what]} of {n}")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
