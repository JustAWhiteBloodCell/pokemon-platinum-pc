"""The story's first stretch, for tests/field_match_test.cpp (PT_FIELD_MATCH): make_states.py's walk from
newgame-jit.dst to the first battle, every key and what it did. The seed is what the state holds; nothing is written.
    tools/harness/run.sh tools/harness/field_match.py ROM OUT [--last FRAME]
Lines, frames counted from the state:
    g GENERATOR                  the field generator as it starts
    n PLAYER FRIEND              the names' 16 bytes each (hex): a page's length, and so its keys, depend on them
    k FRAME KEY                  held from that frame, - for none
    o FRAME WORDS                a step of the walk begins
    s FRAME ZONE X Z GENERATOR   after that frame, when one changed; 0 65535 while a map loads
    d FRAME                      a draw of the field generator
    r FRAME                      the keys are read on this frame and every second one after it, until the next such line
    m FRAME DATA MONEY COUNT     at the end of a step, on a change: the variables then the flags (hex), the party's size
Interpreter; about 4 min to the battle. Prints numbers only; OUT holds a state of the player's game and stays local."""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_states as ms  # noqa: E402
from nds import DEFAULT_RTC, RNG_LCG, ROOT, Nds  # noqa: E402

BLOCK0, ZONE, DRAW = 0x0227E1B0, 0x0227F430, 0x0201D2E8
VARS, SIZE = 0xDAC, 0x240 + 0x16C       # the variables, then the flags
NAMES, NAME = (0x68, 0x27E8), 16
MONEY, PARTY_COUNT = 0x7C, 0x98 + 4
KEYS = 0x021BF67C + 0x44                 # the held keys, written as a pass reads them (docs/re/options.md)


class Enough(Exception):
	"""The frame to stop at is reached."""


class Logged(Nds):
	start, last, held, stop, out = 0, None, (), 0, None

	def say(self, kind: str, *words) -> None:
		print(kind, *words, file=self.out)

	def now(self) -> int:
		return self.frame - self.start

	def run(self, frames: int, render: int = 0, trace=None) -> list[bytes]:
		at = self.now()
		if self.out and at >= self.stop:
			raise Enough
		rows = super().run(frames, render, [(ZONE, 4), (ms.TILE_X, 2), (ms.TILE_Y, 2), (RNG_LCG, 4)])
		for k, row in enumerate(rows):
			seen = struct.unpack("<IHHI", row)
			if self.out and seen != self.last:
				self.say("s", at + k, *seen[:3], f"{seen[3]:08x}")
				self.last = seen
		return []

	def hold(self, *keys: str) -> None:
		if self.out and keys != self.held:
			self.say("k", self.now(), *(keys or "-"))
			self.held = keys
		super().hold(*keys)


class Steps(ms.Driver):
	kept: tuple | None = None

	def step(self, name: str, *words):
		self.n.say("o", self.n.now(), name, *words)

	def end(self) -> None:
		data = self.n.read(BLOCK0 + VARS, SIZE).hex(), self.n.u32(BLOCK0 + MONEY), self.n.u32(BLOCK0 + PARTY_COUNT)
		if data != self.kept:
			self.n.say("m", self.n.now(), *data)
			self.kept = data

	def walk(self, direction: str, tiles: int, expect=None) -> None:
		self.step("walk", direction, tiles)
		super().walk(direction, tiles, expect)
		self.end()

	def press(self, key: str, hold: int = 6, release: int = 30, times: int = 1) -> None:
		self.step("press", key, times)
		super().press(key, hold, release, times)
		self.end()

	def wait(self, frames: int) -> None:
		self.step("wait", frames)
		super().wait(frames)
		self.end()


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("rom")
	ap.add_argument("out")
	ap.add_argument("--last", type=int, default=1 << 30)
	a = ap.parse_args()
	n = Logged(a.rom, jit=False, rtc=DEFAULT_RTC, battery=str(ROOT / ".harness/battery/field_match"))
	n.load(ms.STATES / "newgame-jit.dst")
	draws = [0]
	with open(a.out, "w") as out:
		n.start, n.stop, n.out = n.frame, a.last, out
		n.say("g", f"{n.u32(RNG_LCG):08x}")
		n.say("n", *(n.read(BLOCK0 + at, NAME).hex() for at in NAMES))

		def drew(_a: int, _s: int) -> None:
			draws[0] += 1
			n.say("d", n.now())
		n.hook("exec", DRAW, drew, 2)
		phase = [None]

		def read(_a: int, _s: int) -> None:
			if phase[0] != n.now() % 2:
				phase[0] = n.now() % 2
				n.say("r", n.now())
		n.hook("write", KEYS, read, 2)
		steps = Steps(n)
		steps.end()
		try:
			ms.battle(steps)
		except Enough:
			pass
		n.hook("exec", DRAW, None)
		n.hook("write", KEYS, None)
		n.out = None
	print(f"{n.frame - n.start} frames, {draws[0]} draws, zone {n.u32(ZONE)} at {steps.tile()}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
