"""A level from the field bag's Rare Candy (docs/design/field-menus.md, A level). From grass-jit.dst the first member
becomes the case's Turtwig and the medicine pocket holds its candies; USE gives it to that member, then A is pressed once
a second, or B at the forget question of a `no` case. Checked: the lines and sounds of the party screen with their
frames from the A on the member, and the member after it. Interpreter, a process a case, under a minute each.
usage: run.sh menu_candy.py ROM [CASE ...]
"""
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import evolution_battle as eb  # noqa: E402
from evolution_items import MEDICINE, RARE_CANDY  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Rom  # noqa: E402

FETCHES, SOUND = (0x0200B1EC, 0x0200B1B8), eb.HEARD["sound"]   # a bank's entry read, r1 it; a sequence played, r0 it
NO_EFFECT, ELEVATED, LEARNED, FORGET, STOP, KEPT, WHICH, POOF, TAUGHT = 105, 193, 194, 52, 55, 58, 59, 60, 61
GAINS, TOTALS = 191, 192   # a row of the windows, read once a stat
LINES = (NO_EFFECT, ELEVATED, LEARNED, FORGET, STOP, KEPT, WHICH, POOF, TAUGHT, GAINS, TOTALS)
TURTWIG, CURSE, FOUR = 387, 174, (33, 110, 71, 45)
FRAMES, BACK_IN_BAG, PRESS_EVERY = 2700, 94, 60


class Case(NamedTuple):
	level: int               # before the candy, plus one: evolution_battle.py's member is one level below
	lines: tuple
	moves: tuple
	known: tuple = (33,)
	hp: tuple = (30, 30)
	left: int = 0            # candies after it
	no: bool = False
	item: int = 0            # held
	uses: int = 1            # of a candy, one after the other; the bag holds as many


WINDOWS = (ELEVATED, GAINS, TOTALS)
CASES = {
	"free": Case(17, (*WINDOWS, LEARNED), (33, CURSE, 0, 0)),
	"four-yes": Case(17, (*WINDOWS, FORGET, WHICH, POOF, TAUGHT), (CURSE, *FOUR[1:]), FOUR),
	"four-no": Case(17, (*WINDOWS, FORGET, STOP, KEPT), FOUR, FOUR, no=True),
	"none": Case(16, WINDOWS, (33, 0, 0, 0)),
	"fainted": Case(16, WINDOWS, (33, 0, 0, 0), hp=(0, 30)),
	"top": Case(100, (*WINDOWS, NO_EFFECT), (33, 0, 0, 0), left=1, uses=2, item=eb.EVERSTONE),
}


def run(path: str, label: str) -> None:
	c, rom = CASES[label], Rom(Path(path).read_bytes())
	n = Nds(path, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
	n.load(bt.STATES / "grass-jit.dst")
	eb.member(n, eb.PARTY, eb.Case(TURTWIG, c.level, TURTWIG, item=c.item, moves=c.known), rom, TURTWIG, c.hp)
	n.write(MEDICINE, struct.pack("<HHHH", RARE_CANDY, c.uses, 0, 0))
	n.run(10)
	frame, lines, sounds = [-1], [], []
	for fetch in FETCHES:
		n.hook("exec", fetch, lambda _a, _s: lines.append((n.register("r1"), frame[0])))
	n.hook("exec", SOUND, lambda _a, _s: sounds.append((hex(n.register("r0")), frame[0])))
	for key, wait in (("x", 30), ("down", 12), ("a", 90), ("right", 30), ("a", 40), ("a", 90)):
		n.hold(key)
		n.run(2)
		n.hold()
		n.run(wait)
	before = eb.line(n, eb.PARTY)
	lines.clear()
	sounds.clear()
	for f in range(FRAMES):
		frame[0] = f
		asked = [e for e, _ in lines if e in LINES]
		if sum(e == BACK_IN_BAG for e, _ in lines) == c.uses:
			break
		key = "b" if c.no and asked and asked[-1] == FORGET else "a"
		n.hold(*((key,) if f % PRESS_EVERY < eb.PRESS_FRAMES else ()))
		n.run(1)
	told = []
	for e, at in lines:
		if e in LINES and (not told or told[-1][0] != e):
			told.append((e, at))
	moves = struct.unpack_from("<4H", eb.decoded(n, eb.PARTY)[2]["B"])
	left = n.u16(MEDICINE + 2)
	ok = tuple(e for e, _ in told) == c.lines and moves == c.moves and left == c.left
	print(f"\n== {label}: {'ok' if ok else 'DIFFERS'} lines {told} sounds {sounds} moves {moves} left {left}")
	print(f"== before {before}\n== after  {eb.line(n, eb.PARTY)}", flush=True)
	n.close()


def main() -> int:
	rom, names = sys.argv[1], sys.argv[2:]
	if len(names) == 1:
		run(rom, names[0])
		return 0
	for name in names or CASES:   # one emulator a process
		subprocess.run([sys.executable, __file__, rom, name], check=True)
	return 0


if __name__ == "__main__":
	sys.exit(main())
