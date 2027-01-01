#!/usr/bin/env python3
"""What Trick says and where the items end up (docs/re/battle-moves-2.md, Trick and Switcheroo): a wild single battle and a trainer's,
with what each battler holds written in memory. Printed: each line's entry by frame from the choice, both held items at the turn's
end, and for a won wild battle the first party member's held item before and after it, in the save's own party.

	run.sh tools/harness/view_battle_trick.py ROM [CASE...]

Interpreter. Prints numbers only."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_doubles import ABILITY, HP, ITEM, MAX_HP, SPEED, TYPES, u16  # noqa: E402
from battle_force import BATTLER_SIZE, BATTLERS, STATES  # noqa: E402
from battle_turns import crypt, ENTRY, ORDERS, PARTY  # noqa: E402
from view_battle_scene import MENU_SETTLES  # noqa: E402
from view_battle_stages import log, opened, SPLASH  # noqa: E402
from view_battle_unsaid import TACKLE, turn, WILD, WILD_MENU  # noqa: E402

TRICK, SITRUS, BELL, STICKY_HOLD = 271, 158, 218, 60
AFTER_WIN, STEP = 3600, 60   # the frames to watch once the foe has fallen, and between two presses of A
# Per case: the turns, each both battlers' moves; the items; what else is written.
CASES = {"both": (((TRICK, SPLASH),), (SITRUS, BELL), {}), "give": (((TRICK, SPLASH),), (BELL, 0), {}),
         "take": (((TRICK, SPLASH),), (0, BELL), {}), "none": (((TRICK, SPLASH),), (0, 0), {}),
         "sticky": (((TRICK, SPLASH),), (BELL, 0), {(1, ABILITY): bytes([STICKY_HOLD])}),
         "theirs": (((SPLASH, TRICK),), (SITRUS, BELL), {}),
         "won-take": (((TRICK, SPLASH), (TACKLE, SPLASH)), (0, BELL), {(1, HP): u16(1)}),
         "won-give": (((TRICK, SPLASH), (TACKLE, SPLASH)), (BELL, 0), {(1, HP): u16(1)})}


def kept(n) -> int:
	"""The held item of the save's first party entry (saves.md, Party entry): section A's second word."""
	entry = n.read(PARTY, ENTRY)
	pid, _, check = struct.unpack_from("<IHH", entry)
	return crypt(list(struct.unpack_from("<64H", entry, 8)), check)[16 * ORDERS[(pid >> 13 & 31) % 24].index("A") + 1]


def play(n, name: str, trainer: str | None) -> None:
	turns, items, extra = CASES[name]
	n.load(STATES / (trainer or WILD))
	n.run(0 if trainer else WILD_MENU)
	values = {**{(b, f): u16(200) for b in (0, 1) for f in (HP, MAX_HP)}, (0, SPEED): u16(99), (1, SPEED): u16(9),
	          **{(b, ABILITY): bytes([0]) for b in (0, 1)}, **{(b, TYPES): bytes(2) for b in (0, 1)},
	          **{(b, ITEM): u16(item) for b, item in enumerate(items)}, **extra}
	before = kept(n)
	print("\ncase", name, "trainer" if trainer else "wild")
	for k, (mine, theirs) in enumerate(turns):
		if k:
			n.run(MENU_SETTLES)
		start = turn(n, mine, theirs, values if k == 0 else {})
		print("turn", k + 1, "lines", *[f"{f - start}:{what[1]}" for f, kind, what in log if kind == "line" and f >= start],
		      "items", *[n.u16(BATTLERS + BATTLER_SIZE * b + ITEM) for b in (0, 1)])
	if name.startswith("won-"):
		for _ in range(AFTER_WIN // STEP):
			n.press("a", release=STEP)
		print("party item", before, "then", kept(n))
	sys.stdout.flush()


def main() -> int:
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	n, state = opened(sys.argv[1], False)
	for name in sys.argv[2:] or CASES:
		for trainer in (None,) if name.startswith("won-") else (None, state):
			play(n, name, trainer)
	return 0


if __name__ == "__main__":
	sys.exit(main())
