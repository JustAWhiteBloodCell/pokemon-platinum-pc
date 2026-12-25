"""Tests of the ROM readers on synthetic images built here: well-formed ones read back, truncated and corrupt ones are
refused with Malformed. No game data."""
import collections
import struct
import sys
import unittest
from unittest import mock
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_rom  # noqa: E402
import ndsfs  # noqa: E402
from ndsfs import Malformed  # noqa: E402


def align(n, a):
	return (n + a - 1) // a * a


def fnt(tree):
	"""tree: {name: bytes or subtree}. Returns (fnt bytes, [file bytes in id order]), files numbered from 0."""
	dirs, files = [], []

	def collect(t, parent):
		index = len(dirs)
		dirs.append(None)
		entries, children = bytearray(), []
		first = len(files)
		for name, v in t.items():
			if isinstance(v, dict):
				children.append((name, v))
			else:
				entries += bytes([len(name)]) + name.encode()
				files.append(v)
		dirs[index] = [first, parent, entries, []]
		for name, v in children:
			child = collect(v, 0xF000 + index)
			dirs[index][3].append((name, child))
		return index

	collect(tree, None)
	lists = []
	for first, parent, entries, children in dirs:
		for name, child in children:
			entries += bytes([0x80 | len(name)]) + name.encode() + struct.pack("<H", 0xF000 + child)
		lists.append(bytes(entries) + b"\0")
	table, off = bytearray(), 8 * len(dirs)
	for i, (first, parent, _, _) in enumerate(dirs):
		table += struct.pack("<IHH", off, first, len(dirs) if i == 0 else parent)
		off += len(lists[i])
	return bytes(table) + b"".join(lists), files


def build_rom(tree, overlays=(), code=b"CPUE"):
	"""A small image laid out as rom.md says, ids 0.. for overlays, then the named files."""
	names_fnt, named = fnt(tree)
	# Named files take ids after the overlays: rebase the FNT's first-file ids.
	table = bytearray(names_fnt)
	for i in range(struct.unpack_from("<H", table, 6)[0]):
		first = struct.unpack_from("<H", table, 8 * i + 4)[0]
		struct.pack_into("<H", table, 8 * i + 4, first + len(overlays))
	all_files = list(overlays) + named
	image = bytearray(0x4000)
	pos = 0x4000

	def put(blob, gap_to=0x200):
		nonlocal pos, image
		start = pos
		image += blob
		pos += len(blob)
		pad = align(pos, gap_to) - pos
		image += b"\xff" * pad
		pos += pad
		return start

	arm9 = bytes(0x100)
	params = 0x80
	arm9 = bytearray(arm9)
	struct.pack_into("<8I", arm9, params, 0x02000100, 0x02000100, 0, 0, 0, 0, 0, ndsfs.NITRO_FOOTER_MAGIC)
	a9 = put(bytes(arm9) + struct.pack("<3I", ndsfs.NITRO_FOOTER_MAGIC, params, 0))
	ovt = bytearray()
	for i, ov in enumerate(overlays):
		ovt += struct.pack("<8I", i, 0x02100000, len(ov), 0, 0x02100000, 0x02100000, i, 0)
	ovt_off = put(bytes(ovt))
	a7 = put(bytes(0x40))
	fnt_off = put(bytes(table))
	fat_off = pos
	fat = bytearray(8 * len(all_files))
	put(bytes(fat))
	banner = bytearray(0x840)
	struct.pack_into("<H", banner, 0, 1)
	struct.pack_into("<H", banner, 2, ndsfs.crc16(banner[0x20:]))
	banner_off = put(bytes(banner))
	used = pos
	for i, f in enumerate(all_files):
		s = put(f)
		used = s + len(f)
		struct.pack_into("<II", image, fat_off + 8 * i, s, used)
	shift = 0
	while 0x20000 << shift < used:
		shift += 1
	image += b"\xff" * ((0x20000 << shift) - len(image))
	h = bytearray(0x200)
	h[0:4] = b"TEST"
	h[0x0C:0x10] = code
	h[0x10:0x12] = b"01"
	h[0x14] = shift
	struct.pack_into("<4I", h, 0x20, a9, 0x02000000, 0x02000000, 0x100)
	struct.pack_into("<4I", h, 0x30, a7, 0x02380000, 0x02380000, 0x40)
	struct.pack_into("<2I", h, 0x40, fnt_off, len(table))
	struct.pack_into("<2I", h, 0x48, fat_off, len(fat))
	struct.pack_into("<2I", h, 0x50, ovt_off, len(ovt))
	struct.pack_into("<I", h, 0x68, banner_off)
	struct.pack_into("<2I", h, 0x80, used, 0x4000)
	struct.pack_into("<H", h, 0x15C, ndsfs.crc16(h[0xC0:0x15C]))
	struct.pack_into("<H", h, 0x15E, ndsfs.crc16(h[:0x15E]))
	image[0:0x200] = h
	return bytes(image)


def narc(members):
	image, entries = bytearray(), bytearray()
	for m in members:
		image += b"\xff" * (align(len(image), 4) - len(image))
		entries += struct.pack("<II", len(image), len(image) + len(m))
		image += m
	image += b"\xff" * (align(len(image), 4) - len(image))
	btaf = b"BTAF" + struct.pack("<IHH", 12 + len(entries), len(members), 0) + entries
	btnf = b"BTNF" + struct.pack("<I", 16) + bytes.fromhex("0400000000000100")
	gmif = b"GMIF" + struct.pack("<I", 8 + len(image)) + image
	body = btaf + btnf + gmif
	return b"NARC" + struct.pack("<HHIHH", 0xFFFE, 0x0100, 16 + len(body), 16, 3) + body


def lz10_literals(data):
	"""Encode with literals only: valid, if not small."""
	out = bytearray([0x10]) + len(data).to_bytes(3, "little")
	for i in range(0, len(data), 8):
		out += b"\0" + data[i:i + 8]
	return bytes(out)


class RomTest(unittest.TestCase):
	def setUp(self):
		self.tree = {"a.bin": b"x" * 5, "d": {"b.bin": b"yy", "e": {"c.bin": b"zzz"}}, "f.bin": b"w"}
		self.rom = build_rom(self.tree, overlays=[bytes(32), bytes(64)])

	def test_reads_back(self):
		r = ndsfs.Rom(self.rom)
		self.assertEqual(r.header.game_code, b"CPUE")
		self.assertEqual(len(r.overlays), 2)
		self.assertEqual(sorted(r.names.values()), ["a.bin", "d/b.bin", "d/e/c.bin", "f.bin"])
		by_name = {v: k for k, v in r.names.items()}
		self.assertEqual(r.file(by_name["d/e/c.bin"]), b"zzz")
		self.assertEqual(r.file(by_name["f.bin"]), b"w")

	def synthetic_counts(self, **counts):
		"""Run the checker with this image's tree and overlay counts in place of the ROM's; returns the failed claims."""
		values = {"MAX_DIR_DEPTH": 2, "OVERLAY_ADDRESSES": 1, "OVERLAYS_AT_COMMON_ADDRESS": 2, **counts}
		seen, bad = collections.Counter(), collections.Counter()
		with mock.patch.multiple(check_rom, **values):
			check_rom.check(self.rom, seen, bad)
		# The synthetic image has no data in the two header windows.
		del bad["0x200-0x3FFF zero outside two windows of data"]
		return +bad

	def test_checker_passes_on_synthetic_image(self):
		self.assertEqual(self.synthetic_counts(), collections.Counter())

	def test_checker_fails_on_wrong_tree_and_overlay_counts(self):
		self.assertEqual(list(self.synthetic_counts(MAX_DIR_DEPTH=1)), ["directories at most 1 levels below the root"])
		self.assertEqual(list(self.synthetic_counts(OVERLAY_ADDRESSES=2)), ["overlays have 2 load addresses"])
		self.assertEqual(list(self.synthetic_counts(OVERLAYS_AT_COMMON_ADDRESS=1)),
		                 ["1 overlays share the most common load address"])

	def test_truncated_anywhere_is_refused(self):
		for n in (0, 0x100, 0x1FF):
			with self.assertRaises(Malformed):
				ndsfs.Rom(self.rom[:n])
		# Cut inside the file area: a FAT entry now points past the end.
		r = ndsfs.Rom(self.rom)
		with self.assertRaises(Malformed):
			ndsfs.Rom(self.rom[:max(e for _, e in r.files) - 1])

	def test_corrupt_tables_are_refused(self):
		h = ndsfs.Header(self.rom)
		cases = []
		bad = bytearray(self.rom)
		struct.pack_into("<I", bad, h.fat[0], 0xFFFFFFF0)  # start past end
		cases.append(bad)
		bad = bytearray(self.rom)
		struct.pack_into("<I", bad, 0x4C, 7)  # FAT size not a multiple of 8
		cases.append(bad)
		bad = bytearray(self.rom)
		struct.pack_into("<H", bad, h.fnt[0] + 6, 0)  # no directories
		cases.append(bad)
		bad = bytearray(self.rom)
		struct.pack_into("<H", bad, h.fnt[0] + 6, 0x2000)  # too many directories
		cases.append(bad)
		bad = bytearray(self.rom)
		struct.pack_into("<I", bad, h.fnt[0], 0xFFFF)  # name list past the table
		cases.append(bad)
		bad = bytearray(self.rom)
		struct.pack_into("<I", bad, 0x44, 9)  # FNT cut short
		cases.append(bad)
		bad = bytearray(self.rom)
		struct.pack_into("<H", bad, h.fnt[0] + 8 + 6, 0xF001)  # a directory naming itself as parent
		cases.append(bad)
		for i, c in enumerate(cases):
			with self.subTest(i), self.assertRaises(Malformed):
				ndsfs.Rom(bytes(c))

	def test_cycle_in_tree_is_refused(self):
		table, _ = fnt({"d": {"x": b""}})
		# Point the subdirectory's list at the root's list, so the root is reached again through it.
		t = bytearray(table)
		struct.pack_into("<I", t, 8, struct.unpack_from("<I", t, 0)[0])
		struct.pack_into("<H", t, 8 + 6, 0xF001)
		with self.assertRaises(Malformed):
			ndsfs.read_fnt(bytes(t), 10)


class NarcTest(unittest.TestCase):
	def test_reads_back(self):
		a = ndsfs.Narc(narc([b"abc", b"", b"12345"]))
		self.assertEqual([a.member(i) for i in range(3)], [b"abc", b"", b"12345"])

	def test_truncated_is_refused(self):
		f = narc([b"abc", b"12345"])
		for n in range(len(f)):
			with self.subTest(n), self.assertRaises(Malformed):
				ndsfs.Narc(f[:n])

	def test_corrupt_is_refused(self):
		f = bytearray(narc([b"abc", b"12345"]))
		cases = []
		c = bytearray(f)
		struct.pack_into("<I", c, 16 + 12 + 8 + 4, 0x1000)  # second member ends past the image
		cases.append(c)
		c = bytearray(f)
		struct.pack_into("<H", c, 16 + 8, 50)  # count larger than the table
		cases.append(c)
		c = bytearray(f)
		c[16:20] = b"XXXX"  # wrong chunk
		cases.append(c)
		c = bytearray(f)
		struct.pack_into("<I", c, 16 + 4, 4)  # chunk smaller than its own header
		cases.append(c)
		c = bytearray(f)
		struct.pack_into("<II", c, 16 + 12, 3, 1)  # start after end
		cases.append(c)
		for i, c in enumerate(cases):
			with self.subTest(i), self.assertRaises(Malformed):
				ndsfs.Narc(bytes(c))


class Lz10Test(unittest.TestCase):
	def test_literals_and_overlapping_copy(self):
		# "ab", then copy 6 bytes from 2 back: "abababab".
		stream = bytes([0x10, 8, 0, 0, 0b00100000]) + b"ab" + bytes([(6 - 3) << 4, 1])
		self.assertEqual(ndsfs.lz10(stream), (b"abababab", len(stream)))

	def test_member_rule(self):
		data = bytes(range(13))
		s = lz10_literals(data)
		self.assertEqual(ndsfs.lz10_member(s), data)
		self.assertEqual(ndsfs.lz10_member(s + bytes((-len(s)) % 4)), data)
		self.assertIsNone(ndsfs.lz10_member(s + b"\x01"))  # a non-zero tail
		self.assertIsNone(ndsfs.lz10_member(s + bytes(8)))  # more than padding
		self.assertIsNone(ndsfs.lz10_member(b"\x10\0\0\0\0\0\0\0"))  # declared size zero

	def test_truncated_is_refused(self):
		s = lz10_literals(bytes(range(20)))
		for n in range(len(s)):
			with self.subTest(n), self.assertRaises(Malformed):
				ndsfs.lz10(s[:n])

	def test_corrupt_is_refused(self):
		with self.assertRaises(Malformed):  # reference before the start
			ndsfs.lz10(bytes([0x10, 4, 0, 0, 0x80, 0x10, 0x05]))
		with self.assertRaises(Malformed):  # copy past the declared size
			ndsfs.lz10(bytes([0x10, 3, 0, 0, 0x40]) + b"a" + bytes([0xF0, 0]))
		with self.assertRaises(Malformed):
			ndsfs.lz10(b"\x11\x01\0\0a")


if __name__ == "__main__":
	unittest.main()
