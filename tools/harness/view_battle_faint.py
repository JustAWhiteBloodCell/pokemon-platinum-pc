"""How a fainted Pokémon leaves the picture (docs/design/battle-view.md, Playing): a hit takes the last HP of a wild
Pokémon, a trainer's, one of two foes and the player's own, and every frame's top screen is compared with the settled
one after. Printed, in frames from the fetch of its fainted line: when its picture first sinks, the highest row that
still differs in each frame of the sinking, when it is gone, and when its HP box is gone. Checked: the picture is gone
before the line, the box within BOX_GONE after it, and both before the experience's line. Interpreter, about 15 s a case.
usage: run.sh view_battle_faint.py ROM [CASE ...]
"""
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(1, str(Path(__file__).resolve().parents[1] / "re"))
import battle_turns as bt  # noqa: E402
from battle_doubles import ATTACK, MOVES, PP, SPEED, STATE3  # noqa: E402
from nds import Nds  # noqa: E402

FETCH = 0x0200B1EC      # the routine that reads a message: r1 the entry
FAINTED = (30, 31, 32)  # bank 368: the player's own, a wild one, a trainer's
STRONG, SLOW, TACKLE = 200, 1, 33
WIDTH, AFTER, BOX_GONE, MOST = 256, 60, 20, 900
SINKS = 18              # frames before the line
EXPERIENCE = 1          # bank 368's


class Case(NamedTuple):
	state: str
	falls: dict       # by battler that may fall, with 1 HP: where its picture and its box are, clear of the others'


# Areas are left, top, right, bottom on the top screen.
FOE = {1: ((150, 8, 240, 96), (0, 18, 120, 56))}
CASES = {
	"wild": Case(bt.TWO, FOE),
	"trainer": Case(bt.TRAINER, FOE),
	"double": Case(STATE3, {1: ((200, 40, 240, 76), (0, 4, 116, 27)), 3: ((155, 30, 198, 88), (0, 31, 116, 56))}),
	"own": Case(bt.TWO, {0: ((20, 70, 120, 140), (130, 100, 256, 140))}),
}


def differs(a: bytes, b: bytes, area: tuple) -> int | None:
	"""The highest row of `area` where the two pictures differ, if any."""
	left, top, right, bottom = area
	for y in range(top, bottom):
		row = slice((y * WIDTH + left) * 3, (y * WIDTH + right) * 3)
		if a[row] != b[row]:
			return y
	return None


def run(rom: str, label: str) -> bool:
	c = CASES[label]
	n = Nds(rom, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
	n.load(bt.STATES / c.state)
	own = 0 in c.falls
	for b in range(4 if c.state == STATE3 else 2):
		at = bt.BATTLERS + bt.BATTLER_SIZE * b
		n.write(at + MOVES, struct.pack("<4H", *[TACKLE] * 4))
		n.write(at + PP, bytes([35] * 4))
		if b % 2 == 0:
			n.write(at + ATTACK, bt.u16(STRONG))
			n.write(at + SPEED, bt.u16(SLOW if own else STRONG))
		if b in c.falls:
			n.write(at + bt.HP, bt.u16(1))
	line, shots, read = [], [], []

	def fetched(_a, _s):
		read.append((n.frame, n.register("r1")))
		if n.register("r1") in FAINTED and not line:
			line.append(n.frame)
	n.hook("exec", FETCH, fetched)
	down = lambda: [b for b in c.falls if n.u16(bt.BATTLERS + bt.BATTLER_SIZE * b + bt.HP) == 0]  # noqa: E731
	for f in range(MOST):
		if down():
			break
		n.hold(*(("a",) if f % 6 == 0 else ()))
		n.run(4)
	n.hold()
	fallen = down()[0]
	while not line or n.frame < line[0] + AFTER:
		n.run(1, render=1)
		shots.append((n.frame, n.screens()[:WIDTH * 192 * 3]))
		if len(shots) > MOST:
			raise SystemExit(f"{label}: no fainted line")
	settled, (picture, box) = shots[-1][1], c.falls[fallen]
	high = [(f - line[0], differs(s, settled, picture)) for f, s in shots]
	still = next(y for f, y in high if f == -SINKS - 2)
	sinking = [(f, y) for f, y in high if f >= -SINKS - 2 and y != still]
	starts, gone = sinking[0][0], next(f for f, y in sinking if y is None)
	unboxed = next(f for (f, s), k in zip(shots, high) if f >= line[0] - 60 and differs(s, settled, box) is None) - line[0]
	ok = starts == -SINKS and gone <= 0 <= unboxed <= BOX_GONE and EXPERIENCE not in [e for f, e in read if f < line[0] + unboxed]
	print(f"== {label} battler {fallen} {'ok' if ok else 'DIFFERS'}: sinks from {starts}, rows {[y for f, y in high if starts - 1 <= f <= gone]}, gone at {gone}, box gone at {unboxed}", flush=True)
	n.close()
	return ok


def main() -> int:
	rom, names = sys.argv[1], sys.argv[2:]
	if len(names) == 1:
		return 0 if run(rom, names[0]) else 1
	bad = [name for name in names or CASES   # one emulator a process
	       if subprocess.run([sys.executable, __file__, rom, name], check=False).returncode != 0]
	print("view_battle_faint:", f"differ: {bad}" if bad else "all ok")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
