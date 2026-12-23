#!/usr/bin/env python3
"""Drive the pinned, patched DeSmuME library (libdesmume) headless, in this process.

Run through tools/harness/run.sh, which starts Python inside the Flatpak SDK the library was built in.
Times are emulated frames (about 59.83 a second), never host time. See docs/harness.md.
"""
from __future__ import annotations

import atexit
import ctypes
import hashlib
import inspect
import os
import struct
import zlib
from pathlib import Path
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[2]


def jobs() -> int:
	"""How many emulators a script runs side by side: PT_HARNESS_JOBS, else one per core (docs/harness.md, Memory)."""
	return max(1, int(os.environ.get("PT_HARNESS_JOBS") or os.cpu_count() or 2))
LIB = ROOT / ".harness/desmume/build/libdesmume.so"
BATTERY = ROOT / ".harness/battery"
STATES = ROOT / ".harness/states"
PIN = ROOT / "tools/harness/pin.env"  # the emulator's revision, which every state depends on

# Bit positions in the keypad word the library takes.
KEYS = {"a": 0, "b": 1, "select": 2, "start": 3, "right": 4, "left": 5, "up": 6, "down": 7,
        "r": 8, "l": 9, "x": 10, "y": 11}
SCREEN_W, SCREEN_H = 256, 192
# The fixed real-time clock every run starts from, unless a run asks for another.
DEFAULT_RTC = (2026, 1, 1, 12, 0, 0)


def keymask(*names: str) -> int:
	mask = 0
	for n in names:
		if n not in KEYS:
			raise ValueError(f"unknown key {n!r}; known: {', '.join(KEYS)}")
		mask |= 1 << KEYS[n]
	return mask


WATCH_KINDS = {"write": 0, "read": 1, "exec": 2}

# The game's random number generators (Pokémon Platinum, CPUE rev 0), docs/re/rng.md. Addresses are ARM9 main RAM.
RNG_LCG = 0x021BFB14          # 32-bit state of the generator most draws use: x' = x * LCG_MUL + LCG_ADD
RNG_MT = 0x021BFB18           # 624-word Mersenne twister table, seeded with the same value
LCG_MUL, LCG_ADD = 0x41C64E6D, 0x6073
MASK32 = 0xFFFFFFFF


def lcg_next(x: int, steps: int = 1) -> int:
	"""The LCG state after `steps` draws."""
	for _ in range(steps):
		x = (x * LCG_MUL + LCG_ADD) & MASK32
	return x


def lcg_draws(before: int, after: int, limit: int = 100_000) -> int | None:
	"""How many draws lead from `before` to `after`, or None if not within `limit`."""
	x = before
	for k in range(limit + 1):
		if x == after:
			return k
		x = (x * LCG_MUL + LCG_ADD) & MASK32
	return None


def rng_seed(year: int, month: int, day: int, hour: int, minute: int, second: int, frames: int) -> int:
	"""The seed the game gives both generators when a game starts, from the clock at that moment and a count of
	frames (docs/re/rng.md, G3). Observed on four boots; the wrap of each part is not observed."""
	return ((((month * day + minute + second) & 0xFF) << 24) + ((hour & 0xFF) << 16) + year - 2000 + frames) & MASK32


class Hit(NamedTuple):
	frame: int    # frame counter when it happened
	kind: str     # write, read or exec
	addr: int
	size: int
	value: int    # after a write, what was read, or the instruction
	pc: int       # ARM9 instruction that did it


# Hook callback: (address, size) -> keep going. Called from inside the emulator, so keep it short.
HOOK = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_uint, ctypes.c_int)


def _load() -> ctypes.CDLL:
	if not LIB.exists():
		raise RuntimeError(f"{LIB} is missing: run tools/harness/bootstrap.sh")
	lib = ctypes.CDLL(str(LIB))
	u32, p = ctypes.c_uint, ctypes.c_void_p
	sig = {
		"desmume_harness_init": ([ctypes.c_int, ctypes.c_char_p], ctypes.c_int),
		"desmume_harness_fix_rtc": ([ctypes.c_int] * 6, None),
		"desmume_harness_frame_counter": ([], ctypes.c_int),
		"desmume_harness_region": ([ctypes.c_char_p, ctypes.POINTER(u32)], p),
		"desmume_harness_run": ([u32, u32, u32, p, p], None),
		"desmume_harness_read_block": ([u32, u32, p], None),
		"desmume_harness_write_block": ([u32, u32, p], None),
		"desmume_open": ([ctypes.c_char_p], ctypes.c_int),
		"desmume_set_language": ([ctypes.c_ubyte], None),
		"desmume_resume": ([], None),
		"desmume_free": ([], None),
		"desmume_savestate_save": ([ctypes.c_char_p], ctypes.c_int),
		"desmume_savestate_load": ([ctypes.c_char_p], ctypes.c_int),
		"desmume_input_keypad_update": ([ctypes.c_ushort], None),
		"desmume_input_set_touch_pos": ([ctypes.c_ushort, ctypes.c_ushort], None),
		"desmume_input_release_touch": ([], None),
		"desmume_memory_read_register": ([ctypes.c_char_p], u32),
		"desmume_memory_write_register": ([ctypes.c_char_p, u32], None),
		"desmume_screenshot": ([p], None),
		"desmume_harness_watch": ([ctypes.c_int, u32, u32, ctypes.c_int], None),
		"desmume_harness_drain": ([p, u32], u32),
		"desmume_harness_dropped": ([], u32),
		"desmume_memory_register_write": ([ctypes.c_int, ctypes.c_int, HOOK], None),
		"desmume_memory_register_read": ([ctypes.c_int, ctypes.c_int, HOOK], None),
		"desmume_memory_register_exec": ([ctypes.c_int, ctypes.c_int, HOOK], None),
	}
	for name, (args, res) in sig.items():
		fn = getattr(lib, name)
		fn.argtypes, fn.restype = args, res
	return lib


def _key_part(value) -> str:
	"""A part of a checkpoint's key: a file by its contents, a function by its source, the rest by repr."""
	if isinstance(value, Path):
		return _file_digest(value)
	return inspect.getsource(value) if inspect.isroutine(value) else repr(value)


def _file_digest(path: str | os.PathLike) -> str:
	with open(path, "rb") as f:
		return hashlib.file_digest(f, "sha256").hexdigest()


class Nds:
	"""One emulated DS. Only one can exist per process: the library keeps global state."""

	_open = False
	_closed = False

	def __init__(self, rom: str | os.PathLike, rtc: tuple[int, ...] = DEFAULT_RTC, language: int = 1,
	             jit: bool = True, battery: str | os.PathLike = BATTERY):
		"""jit: runs repeat within one CPU mode; do not compare RAM of a JIT run with an interpreter run
		unless docs/harness.md says they were found equal. battery: folder for the game's battery save, which is
		<battery>/desmume/<rom name>.dsv; a run that must not depend on an earlier game's save passes an empty folder."""
		if Nds._open:
			raise RuntimeError("one Nds per process: the library is a singleton")
		battery = Path(battery).resolve()
		battery.mkdir(parents=True, exist_ok=True)
		# DeSmuME on Linux resets its paths when it loads a ROM and keeps battery saves in $XDG_CONFIG_HOME/desmume,
		# whatever the battery path set at init says. Point that at this run's folder before the library reads it.
		os.environ["XDG_CONFIG_HOME"] = str(battery)
		self.lib = _load()
		if self.lib.desmume_harness_init(int(jit), str(battery).encode()) != 0:
			raise RuntimeError("desmume_harness_init failed")
		Nds._open = True
		# Left open, the library crashes as Python exits (exit 139), and the script's own exit code is lost.
		atexit.register(self.close)
		# Before boot: the game reads the clock while starting and seeds from it.
		self.lib.desmume_harness_fix_rtc(*rtc)
		self.lib.desmume_set_language(language)
		if self.lib.desmume_open(str(rom).encode()) < 0:
			raise RuntimeError(f"could not open {rom}")
		self.lib.desmume_resume()
		self._keys = 0
		self._regions: dict[str, memoryview] = {}
		self._hooks: dict[tuple[str, int], tuple[object, int]] = {}  # keeps callbacks alive while registered
		self.jit = jit

		self._made_from = (Path(rom), tuple(rtc), language, "jit" if jit else "interp")

	def close(self) -> None:
		"""Frees the library; also run at exit for an Nds still open. A second call does nothing."""
		atexit.unregister(self.close)
		if self._closed:
			return
		self._closed = True
		self.lib.desmume_free()
		Nds._open = False

	# --- time and input -------------------------------------------------------------------------------

	@property
	def frame(self) -> int:
		return self.lib.desmume_harness_frame_counter()

	def hold(self, *keys: str) -> None:
		"""Keys held from now on; hold() releases all."""
		self._keys = keymask(*keys)
		self.lib.desmume_input_keypad_update(self._keys)

	def touch(self, x: int | None, y: int | None = None) -> None:
		if x is None:
			self.lib.desmume_input_release_touch()
		else:
			self.lib.desmume_input_set_touch_pos(x, y)

	def run(self, frames: int, render: int = 0, trace: list[tuple[int, int]] | None = None) -> list[bytes]:
		"""Run frames with the held keys. Only the last `render` frames are drawn; the rest skip rasterizing.

		A drawn picture needs 2 drawn frames to settle (the emulator's skip takes effect a frame late), so
		ask for render=2 or more before a screenshot. `trace` is (address, length) regions of the ARM9 bus
		copied after every frame, inside the library; one bytes object per frame comes back.
		"""
		if frames <= 0:
			return []
		trace = trace or []
		regions = (ctypes.c_uint * (2 * len(trace) or 1))(*[v for r in trace for v in r])
		per_frame = sum(length for _, length in trace)
		buf = ctypes.create_string_buffer(per_frame * frames or 1)
		render_from = max(0, frames - render)
		self.lib.desmume_harness_run(frames, render_from, len(trace), regions, buf)
		raw = buf.raw
		return [raw[i * per_frame:(i + 1) * per_frame] for i in range(frames)] if trace else []

	def press(self, *keys: str, frames: int = 4, release: int = 4) -> None:
		"""Tap keys: held for `frames`, then released for `release`."""
		self.hold(*keys)
		self.run(frames)
		self.hold()
		self.run(release)

	# --- memory ---------------------------------------------------------------------------------------

	def region(self, name: str) -> memoryview:
		"""Live view of emulator memory (main, itcm, dtcm, palette, oam, vram), no copy. Read it while
		the emulator is between runs; it changes under you during one."""
		if name not in self._regions:
			size = ctypes.c_uint()
			ptr = self.lib.desmume_harness_region(name.encode(), ctypes.byref(size))
			if not ptr:
				raise ValueError(f"unknown region {name!r}")
			self._regions[name] = memoryview((ctypes.c_ubyte * size.value).from_address(ptr)).cast("B")
		return self._regions[name]

	def read(self, addr: int, length: int) -> bytes:
		"""Bytes as the ARM9 sees them. Main RAM is sliced directly; other addresses go through the bus."""
		if 0x02000000 <= addr and addr + length <= 0x02400000:
			off = addr - 0x02000000
			return bytes(self.region("main")[off:off + length])
		buf = ctypes.create_string_buffer(length)
		self.lib.desmume_harness_read_block(addr, length, buf)
		return buf.raw

	def write(self, addr: int, data: bytes) -> None:
		"""Through the bus, so the JIT sees changed code too."""
		self.lib.desmume_harness_write_block(addr, len(data), data)

	def u8(self, a: int) -> int: return self.read(a, 1)[0]
	def u16(self, a: int) -> int: return struct.unpack("<H", self.read(a, 2))[0]
	def u32(self, a: int) -> int: return struct.unpack("<I", self.read(a, 4))[0]
	def w16(self, a: int, v: int) -> None: self.write(a, struct.pack("<H", v))
	def w32(self, a: int, v: int) -> None: self.write(a, struct.pack("<I", v))

	def watch(self, kind: str, addr: int, size: int = 1, on: bool = True) -> None:
		"""Log every ARM9 write, read or exec ("write", "read", "exec") in [addr, addr+size) inside the
		library; collect with hits(). The fast way to find who touches what. Exec needs Nds(jit=False).
		The harness's own reads never log. Under the JIT not every access path is proven to log: see docs/harness.md."""
		if kind == "exec" and self.jit and on:
			raise RuntimeError("exec watches need Nds(jit=False): the JIT does not call them")
		self.lib.desmume_harness_watch(WATCH_KINDS[kind], addr, size, int(on))

	def hits(self) -> list[Hit]:
		"""Hits logged since the last call, oldest first. Raises if the log overflowed and dropped some."""
		names = {v: k for k, v in WATCH_KINDS.items()}
		out: list[Hit] = []
		buf = (ctypes.c_uint * (6 * 65536))()
		while n := self.lib.desmume_harness_drain(buf, 65536):
			w = buf[:6 * n]
			out.extend(Hit(w[i], names[w[i + 1]], w[i + 2], w[i + 3], w[i + 4], w[i + 5]) for i in range(0, 6 * n, 6))
		if dropped := self.lib.desmume_harness_dropped():
			raise RuntimeError(f"watch log overflowed: {dropped} hits dropped; watch less or drain more often")
		return out

	def hook(self, kind: str, addr: int, fn, size: int = 1) -> None:
		"""Call fn(address, size) when the ARM9 executes ("exec"), reads or writes an address. fn=None removes it.

		Exec hooks fire only without the JIT (Nds(jit=False)). Each hit crosses into Python, so hook narrowly
		and prefer run(trace=...) for watching values over time."""
		if kind == "exec" and self.jit:
			raise RuntimeError("exec hooks need Nds(jit=False): the JIT does not call them")
		reg = getattr(self.lib, f"desmume_memory_register_{kind}")
		if fn:
			cb = HOOK(lambda a, n: (fn(a, n), 1)[1])
			reg(addr, size, cb)
			self._hooks[(kind, addr)] = (cb, size)
		elif (kind, addr) in self._hooks:
			# Clear every byte it was set on: a byte left set would call the freed callback.
			reg(addr, self._hooks.pop((kind, addr))[1], ctypes.cast(None, HOOK))

	def run_until(self, kind: str, addr: int, limit: int, when=None, before_frame=None) -> int:
		"""Run until the event at `addr` for which `when(self)` is true, and return the frames run, the event's
		included. Give `when` for code that many callers share: a cry's routine runs for every species, so check
		the species in its register. `before_frame(n)` runs before frame n, to press keys. Raises after `limit`
		frames, so a run that never met its event is not taken for one that ended."""
		if (kind, addr) in self._hooks:
			raise RuntimeError(f"{kind} {addr:#x} has a hook already; run_until would replace it")
		met = []

		def on_event(_addr, _size):
			if not met and (when is None or when(self)):
				met.append(True)

		self.hook(kind, addr, on_event)
		try:
			for n in range(limit):
				if before_frame:
					before_frame(n)
				self.run(1)
				if met:
					return n + 1
		finally:
			self.hook(kind, addr, None)
		raise RuntimeError(f"{kind} {addr:#x} did not happen as asked within {limit} frames")

	def checkpoint(self, name: str, make, *key) -> Path:
		"""Load the state that `make(self)` reaches, making it only the first time. The state is kept in
		STATES/auto under the name and a hash of the ROM, the emulator's revision, the clock, the CPU mode,
		`make`'s own source and `key`. Name in `key` whatever else the state depends on: the state
		file it starts from, helpers it calls, values it closes over. Every use, the first too, continues from
		the loaded file, so runs repeat."""
		parts = [_key_part(k) for k in (*self._made_from, PIN, make, *key)]
		digest = hashlib.sha256("\0".join(parts).encode()).hexdigest()[:16]
		path = STATES / "auto" / f"{name}-{digest}-{self._made_from[-1]}.dst"
		if not path.exists():
			make(self)
			part = path.with_name(f"{path.name}.{os.getpid()}")
			self.save(part)
			os.replace(part, path)
		self.load(path)
		return path

	def register(self, name: str) -> int:
		return self.lib.desmume_memory_read_register(name.encode())

	def set_register(self, name: str, value: int) -> None:
		self.lib.desmume_memory_write_register(name.encode(), value)

	def rng(self) -> int:
		"""The game's LCG state now."""
		return self.u32(RNG_LCG)

	def pin_rng(self, value: int) -> None:
		"""Set the game's LCG state, for a run that must not depend on luck: call it just before the step under
		test (after any load). The game continues from `value` by the formula (docs/re/rng.md). The Mersenne
		twister is not touched."""
		self.w32(RNG_LCG, value & MASK32)

	def ram_hash(self) -> str:
		return hashlib.sha256(self.region("main")).hexdigest()

	# --- states and pictures --------------------------------------------------------------------------

	def save(self, path: str | os.PathLike) -> None:
		Path(path).parent.mkdir(parents=True, exist_ok=True)
		if not self.lib.desmume_savestate_save(str(path).encode()):
			raise RuntimeError(f"saving {path} failed")

	def load(self, path: str | os.PathLike) -> None:
		if not self.lib.desmume_savestate_load(str(path).encode()):
			raise RuntimeError(f"loading {path} failed")

	def screens(self) -> bytes:
		"""RGB of both screens, top above bottom, 256x384, as last drawn. Only meaningful after a run
		that rendered its last frames."""
		buf = ctypes.create_string_buffer(SCREEN_W * SCREEN_H * 2 * 3)
		self.lib.desmume_screenshot(buf)
		return buf.raw

	def screenshot(self, path: str | os.PathLike, screen: str = "top") -> None:
		"""PNG of one screen ("top", "bottom") or "both"."""
		rgb = self.screens()
		half = SCREEN_W * SCREEN_H * 3
		rgb, h = {"top": (rgb[:half], SCREEN_H), "bottom": (rgb[half:], SCREEN_H), "both": (rgb, 2 * SCREEN_H)}[screen]
		write_png(path, SCREEN_W, h, rgb)


def write_png(path: str | os.PathLike, w: int, h: int, rgb: bytes) -> None:
	def chunk(tag: bytes, data: bytes) -> bytes:
		return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
	rows = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
	Path(path).parent.mkdir(parents=True, exist_ok=True)
	Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
	                      chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))


if __name__ == "__main__":
	import argparse
	ap = argparse.ArgumentParser(description="Boot a ROM headless, run, then save a state and a screenshot.")
	ap.add_argument("rom")
	ap.add_argument("--frames", type=int, default=600)
	ap.add_argument("--load", help="state to start from instead of booting")
	ap.add_argument("--save", help="state to write at the end")
	ap.add_argument("--screenshot", help="PNG of the top screen at the end")
	ap.add_argument("--screen", default="top", choices=["top", "bottom", "both"])
	ap.add_argument("--interpreter", action="store_true", help="no JIT")
	a = ap.parse_args()
	nds = Nds(a.rom, jit=not a.interpreter)
	if a.load:
		nds.load(a.load)
	nds.run(a.frames, render=2 if a.screenshot else 0)
	if a.save:
		nds.save(a.save)
	if a.screenshot:
		nds.screenshot(a.screenshot, a.screen)
	print(f"frame {nds.frame} ram {nds.ram_hash()[:16]}")
