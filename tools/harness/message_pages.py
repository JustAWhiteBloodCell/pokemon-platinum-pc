#!/usr/bin/env python3
"""Checks how the game's message box splits a message into pages (docs/design/play.md, Talking; O35), from
field_timing.py's state inside the friend's house (made from newgame-jit.dst if missing).

The player walks to below the friend's mother and presses A. The text routine (overlay 5, 0x021DD444, game-scripts.md)
is hooked for the message number it is given. After each press the run waits until the box's text stops changing,
counts the lines that hold text, and presses A again, until the box is gone. Claims checked:

- The talk shows message 0 of the script's bank.
- The game shows it as 4 pages of 2, 1, 2 and 2 lines, the box closing on the press after the last: the same split
  as the engine's pagesOf and messagePicture at the text's waits for a new box (0x25BC), the engine's numbers given on
  the command line from tests/play_test.cpp (bank 555, message 0).

Prints one line a claim and exits 1 if any differs. Pictures stay in memory. About 10 s, without the JIT.
usage: run.sh tools/harness/message_pages.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_timing as ft  # noqa: E402
from nds import Nds  # noqa: E402

TEXT_ROUTINE = 0x021DD444
WIDTH = 256
# Top screen rows: the box's upper border, a row of its paper, and the two lines of text (from pictures of the box).
BORDER, PAPER, LINES = 148, 152, ((154, 166), (170, 182))
EXPECTED = [2, 1, 2, 2]


def pixel(top: bytes, x: int, y: int) -> tuple[int, int, int]:
	i = (y * WIDTH + x) * 3
	return top[i], top[i + 1], top[i + 2]


def boxed(top: bytes) -> bool:
	return pixel(top, 128, PAPER) == (248, 248, 248) and all(max(pixel(top, x, BORDER)) < 64 for x in range(16, 240, 8))


def lines(top: bytes) -> int:
	"""Lines with letters (dark pixels), left of the arrow that marks more to come."""
	return sum(any(max(pixel(top, x, y)) < 120 for y in range(a, b) for x in range(10, 226)) for a, b in LINES)


def settle(nds: Nds) -> bytes:
	"""The top screen once the box's text has stopped changing (or the box is gone)."""
	last, same = None, 0
	for _ in range(60):
		nds.run(16, render=2)
		top = nds.screens()[: WIDTH * 192 * 3]
		same = same + 1 if top == last else 0
		if same >= 3:
			return top
		last = top
	return last


def below_mother(rom: str) -> Nds:
	"""A run without the JIT, standing below the friend's mother facing her, ready to press A."""
	if not ft.HOUSE.exists():
		maker = Nds(rom)
		ft.make_house(maker)
		maker.close()
	nds = Nds(rom, jit=False)
	nds.load(str(ft.HOUSE))

	def go(key, until):
		nds.hold(key)
		for _ in range(200):
			nds.run(1)
			if (nds.u16(ft.TILE_X), nds.u16(ft.TILE_Z)) == until:
				break
		nds.hold()
		nds.run(20)

	go("up", (6, 7))
	go("left", (4, 7))
	nds.hold("up")
	nds.run(3)
	nds.hold()
	nds.run(20)
	return nds


def main() -> int:
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	nds = below_mother(sys.argv[1])

	def tile():
		return nds.u16(ft.TILE_X), nds.u16(ft.TILE_Z)

	calls = []
	nds.hook("exec", TEXT_ROUTINE, lambda a, n: calls.append(nds.register("r2")))
	pages = []
	nds.press("a")
	for _ in range(12):
		top = settle(nds)
		if not boxed(top):
			break
		pages.append(lines(top))
		nds.press("a")
	failed = False

	def check(ok, line):
		nonlocal failed
		print(f"{line}: {'ok' if ok else 'differs'}", flush=True)
		failed |= not ok

	check(tile() == (4, 7) and calls[:1] == [0], f"talk from {tile()}: message {calls[:1]}")
	check(pages == EXPECTED, f"pages before the box closes: {len(pages)}, lines {pages}")
	nds.close()  # left open, the library crashes as Python exits and the exit code is lost
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
