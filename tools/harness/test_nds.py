"""Tests of the harness driver. None needs the ROM; WatchTest needs the built library and Flatpak, and skips without."""
import atexit
import shutil
import struct
import subprocess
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
		self.assertEqual(nds.keymask("start", "down", "y"), (1 << 3) | (1 << 7) | (1 << 11))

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


class FakeNds(nds.Nds):
	"""An Nds without the library: frame n fires the exec hooks named for it in `events`, with r0 set."""

	def __init__(self, events=(), made_from=("rom", nds.DEFAULT_RTC, 1, "jit")):
		self.events, self.now, self.r0, self.jit = dict(events), 0, 0, False
		self._hooks, self._made_from, self.loaded = {}, made_from, []

	def hook(self, kind, addr, fn, size=1):
		if fn:
			self._hooks[(kind, addr)] = fn
		else:
			self._hooks.pop((kind, addr))

	def run(self, frames, render=0, trace=None):
		for _ in range(frames):
			addr, self.r0 = self.events.get(self.now, (None, 0))
			self.now += 1
			if fn := self._hooks.get(("exec", addr)):
				fn(addr, 4)

	def register(self, name):
		return self.r0

	def save(self, path):
		Path(path).parent.mkdir(parents=True, exist_ok=True)
		Path(path).write_text(str(self.now))

	def load(self, path):
		self.loaded.append(Path(path))
		self.now = int(Path(path).read_text())


class RunUntilTest(unittest.TestCase):
	CRIES = {3: (0x100, 483), 7: (0x100, 484)}

	def test_stops_at_the_event_asked_for(self):
		self.assertEqual(FakeNds(self.CRIES).run_until("exec", 0x100, 20), 4)
		second = FakeNds(self.CRIES)
		self.assertEqual(second.run_until("exec", 0x100, 20, when=lambda n: n.register("r0") == 484), 8)
		self.assertEqual(second._hooks, {})

	def test_an_event_that_never_comes_is_an_error(self):
		n = FakeNds(self.CRIES)
		with self.assertRaisesRegex(RuntimeError, "within 20 frames"):
			n.run_until("exec", 0x100, 20, when=lambda n: n.register("r0") == 1)
		self.assertEqual(n._hooks, {})

	def test_keeps_a_hook_already_there(self):
		n = FakeNds()
		n.hook("exec", 0x100, print)
		with self.assertRaisesRegex(RuntimeError, "already"):
			n.run_until("exec", 0x100, 5)
		self.assertIn(("exec", 0x100), n._hooks)


class CheckpointTest(unittest.TestCase):
	def setUp(self):
		folder = tempfile.TemporaryDirectory()
		self.addCleanup(folder.cleanup)
		self.addCleanup(setattr, nds, "STATES", nds.STATES)
		nds.STATES = Path(folder.name)
		self.made = 0

	def make(self, n):
		self.made += 1
		n.run(500)

	def test_made_once_and_loaded_each_time(self):
		for _ in range(2):
			n = FakeNds()
			n.checkpoint("door", self.make)
			self.assertEqual((n.now, len(n.loaded)), (500, 1))
		self.assertEqual(self.made, 1)

	def test_made_again_when_what_it_depends_on_changes(self):
		start = nds.STATES / "start.dst"
		start.write_text("a")
		FakeNds().checkpoint("door", self.make, start)
		start.write_text("b")
		FakeNds().checkpoint("door", self.make, start)
		FakeNds(made_from=("rom", nds.DEFAULT_RTC, 1, "interp")).checkpoint("door", self.make, start)
		self.assertEqual(self.made, 3)


class LibraryTest(unittest.TestCase):
	def test_missing_library_is_named(self):
		old = nds.LIB
		nds.LIB = Path("/nonexistent/libdesmume.so")
		try:
			with self.assertRaisesRegex(RuntimeError, "bootstrap.sh"):
				nds._load()
		finally:
			nds.LIB = old


class FakeLib:
	"""Stands in for the library: every call succeeds and desmume_free is counted."""
	def __init__(self):
		self.freed = 0

	def desmume_free(self):
		self.freed += 1

	def __getattr__(self, name):
		return lambda *a: 0


class CloseTest(unittest.TestCase):
	def open(self) -> tuple[nds.Nds, FakeLib]:
		lib = FakeLib()
		old = nds._load
		nds._load = lambda: lib
		battery = tempfile.mkdtemp()
		self.addCleanup(shutil.rmtree, battery)
		try:
			return nds.Nds("rom.nds", battery=battery), lib
		finally:
			nds._load = old

	def test_close_frees_once_and_allows_another(self):
		n, lib = self.open()
		n.close()
		n.close()
		self.assertEqual(lib.freed, 1)
		self.open()[0].close()

	def test_left_open_it_is_freed_at_exit(self):
		n, lib = self.open()
		atexit._run_exitfuncs()  # what Python does as it exits
		self.assertEqual(lib.freed, 1)
		self.assertFalse(nds.Nds._open)



# In the SDK, through run.sh: init the library with no ROM, watch reads of a word of main RAM, read it from the
# harness and as the game would. The harness's own reads must not fire the watch, and the watch's look at the value
# it logs must not fire it again (that recursion crashed every read watch, exit 139).
WATCH_PROBE = """
import ctypes, sys
sys.path.insert(0, sys.argv[1])
import nds
lib = nds._load()
lib.desmume_harness_init(0, sys.argv[2].encode())
lib.desmume_harness_watch(1, 0x02000100, 4, 1)
buf = (ctypes.c_ubyte * 4)()
lib.desmume_harness_read_block(0x02000100, 4, buf)
out = (ctypes.c_uint * 6)()
print("harness reads logged:", lib.desmume_harness_drain(out, 1))
# A data read, as the game's own: logged once, and the hook's look at the value does not fire it again.
lib.desmume_memory_read_long(0x02000100)
print("data reads logged:", lib.desmume_harness_drain(out, 6))
"""


@unittest.skipUnless(nds.LIB.exists() and shutil.which("flatpak"), "needs the built library and Flatpak")
class WatchTest(unittest.TestCase):
	def test_read_watch_survives_the_harness_reading(self):
		battery = nds.BATTERY / "test-watch"
		battery.mkdir(parents=True, exist_ok=True)
		here = Path(__file__).resolve().parent
		r = subprocess.run([str(here / "run.sh"), "-c", WATCH_PROBE, str(here), str(battery)], capture_output=True,
		                   text=True, timeout=120)
		self.assertEqual(r.returncode, 0, r.stderr[-2000:])
		self.assertIn("harness reads logged: 0", r.stdout)
		self.assertIn("data reads logged: 1", r.stdout)

if __name__ == "__main__":
	unittest.main()
