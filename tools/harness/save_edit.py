#!/usr/bin/env python3
"""Edit a battery save (.dsv) in place: write fields of a block and fix the block's CRC (docs/re/saves.md).

	save_edit.py FILE [--block 0] [--half auto] [--no-crc] OFFSET=VALUE[:16|:8] ...

OFFSET and VALUE take 0x. A field is a u32 unless :16 or :8 follows the value. The half is the one whose block
footers hold the larger first word (the newer save); --half 0 or 1 picks one. --no-crc leaves the stored CRC as it was, to see the game refuse the block.
Prints offsets and numbers only."""
import argparse
import struct
import sys

HALF = 0x40000
BLOCKS = [(0x0, 0xCF2C), (0xCF2C, 0x121E4)]
FOOTER = 0x14
MAGIC = 0x20060623


def crc16(data: bytes) -> int:
	"""CRC-16/CCITT: polynomial 0x1021, start 0xFFFF, no final XOR."""
	c = 0xFFFF
	for b in data:
		c ^= b << 8
		for _ in range(8):
			c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
	return c


def footer(d: bytes, half: int, block: int) -> tuple:
	start, size = BLOCKS[block]
	return struct.unpack_from("<IIIIHH", d, half * HALF + start + size - FOOTER)


def valid(d: bytes, half: int, block: int) -> bool:
	start, size = BLOCKS[block]
	base = half * HALF + start
	first, _, stored_size, magic, number, crc = footer(d, half, block)
	return magic == MAGIC and stored_size == size and number == block and crc16(d[base:base + size - FOOTER]) == crc


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("file")
	ap.add_argument("edits", nargs="+")
	ap.add_argument("--block", type=int, default=0, choices=[0, 1])
	ap.add_argument("--half", default="auto", choices=["auto", "0", "1"])
	ap.add_argument("--no-crc", action="store_true")
	a = ap.parse_args()
	d = bytearray(open(a.file, "rb").read())
	if len(d) < 2 * HALF:
		print(f"{a.file}: {len(d)} bytes, shorter than the 0x{2 * HALF:X}-byte chip", file=sys.stderr)
		return 1
	halves = [h for h in (0, 1) if valid(d, h, a.block)]
	if a.half == "auto":
		if not halves:
			print(f"no half holds a valid block {a.block}", file=sys.stderr)
			return 1
		half = max(halves, key=lambda h: footer(d, h, a.block)[0])
	else:
		half = int(a.half)
	start, size = BLOCKS[a.block]
	base = half * HALF + start
	for e in a.edits:
		off_text, _, value_text = e.partition("=")
		value_text, _, bits = value_text.partition(":")
		off, value = int(off_text, 0), int(value_text, 0)
		fmt = {"": "<I", "32": "<I", "16": "<H", "8": "<B"}.get(bits)
		if fmt is None:
			print(f"{e}: width must be 8, 16 or 32", file=sys.stderr)
			return 1
		width = struct.calcsize(fmt)
		if not 0 <= off <= size - FOOTER - width:
			print(f"offset 0x{off:X} is outside block {a.block}'s data", file=sys.stderr)
			return 1
		if not 0 <= value < 1 << (8 * width):
			print(f"{e}: value does not fit in {8 * width} bits", file=sys.stderr)
			return 1
		print(f"half {half} block {a.block} 0x{off:04X}: {struct.unpack_from(fmt, d, base + off)[0]} -> {value}")
		struct.pack_into(fmt, d, base + off, value)
	if not a.no_crc:
		struct.pack_into("<H", d, base + size - 2, crc16(d[base:base + size - FOOTER]))
	open(a.file, "wb").write(d)
	print("crc", "left as it was" if a.no_crc else "fixed", "; block valid:", valid(d, half, a.block))
	return 0


if __name__ == "__main__":
	sys.exit(main())
