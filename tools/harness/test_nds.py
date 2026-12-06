"""Tests of the harness driver that need neither the ROM nor the library."""
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nds  # noqa: E402


class KeymaskTest(unittest.TestCase):
	def test_bits(self):
		self.assertEqual(nds.keymask(), 0)
		self.assertEqual(nds.keymask("a"), 1)
		self.assertEqual(nds.keymask("start", "down", "y"), (1 << 2) | (1 << 7) | (1 << 11))

	def test_unknown_key(self):
		with self.assertRaises(ValueError):
			nds.keymask("touch")


class PngTest(unittest.TestCase):
	def test_round_trip(self):
		w, h = 3, 2
		rgb = bytes(range(w * h * 3))
		with tempfile.TemporaryDirectory() as d:
			p = Path(d) / "x.png"
			nds.write_png(p, w, h, rgb)
			data = p.read_bytes()
		self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
		self.assertEqual(struct.unpack(">II", data[16:24]), (w, h))
		idat_len = struct.unpack(">I", data[33:37])[0]
		rows = zlib.decompress(data[41:41 + idat_len])
		self.assertEqual(rows, b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h)))


class RngTest(unittest.TestCase):
	def test_lcg_matches_its_formula(self):
		self.assertEqual(nds.lcg_next(0), 0x6073)
		self.assertEqual(nds.lcg_next(1), (0x41C64E6D + 0x6073) & 0xFFFFFFFF)
		self.assertEqual(nds.lcg_next(0xFFFFFFFF), (0xFFFFFFFF * 0x41C64E6D + 0x6073) & 0xFFFFFFFF)

	def test_draws_inverts_next(self):
		for x, k in ((0, 0), (0x12345678, 1), (0xCD544DB0, 5), (0x2B0C0990, 1000)):
			self.assertEqual(nds.lcg_draws(x, nds.lcg_next(x, k)), k)

	def test_draws_gives_up(self):
		self.assertIsNone(nds.lcg_draws(0, nds.lcg_next(0, 50), limit=10))

	def test_seed_parts(self):
		# Values seen in the harness (docs/re/rng.md, G3).
		self.assertEqual(nds.rng_seed(2026, 1, 1, 12, 0, 0, 0), 0x010C001A)
		self.assertEqual(nds.rng_seed(2026, 1, 1, 12, 0, 42, 2422), 0x2B0C0990)
		self.assertEqual(nds.rng_seed(2031, 3, 7, 7, 5, 9, 0), 0x2307001F)


class LibraryTest(unittest.TestCase):
	def test_missing_library_is_named(self):
		old = nds.LIB
		nds.LIB = Path("/nonexistent/libdesmume.so")
		try:
			with self.assertRaisesRegex(RuntimeError, "bootstrap.sh"):
				nds._load()
		finally:
			nds.LIB = old


if __name__ == "__main__":
	unittest.main()
