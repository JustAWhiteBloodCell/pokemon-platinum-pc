#!/usr/bin/env python3
"""What the menu says to a move it does not take (docs/design/battle-view.md, A barred move): which line, in which order of reasons,
and which menu follows.

	run.sh tools/harness/view_battle_barred.py ROM [CASE...]

As view_battle_unsaid.py, whose kept menu it starts from. In the turn before, the player uses Recover and the foe what bars it; then
the player picks Recover again (or, under a held Choice item, Tackle). Printed by frame from that pick: the lines, and any draw. At
SHOWN frames a picture of both screens goes to .harness/work/barred-CASE-N.png, then the screen is pressed, and another at the end.
Interpreter. Prints numbers only."""
import sys
from itertools import combinations
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_doubles import HP, ITEM, MAX_HP, moves, SPEED, u16  # noqa: E402
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS, STATES  # noqa: E402
from view_battle_scene import FIGHT, FIRST_MOVE, MENU_SETTLES, WHAT_WILL  # noqa: E402
from view_battle_stages import log, opened, SEED, SPLASH  # noqa: E402
from view_battle_unsaid import draws, touch, TURN  # noqa: E402

RECOVER, TACKLE, DISABLE, TORMENT, TAUNT, HEAL_BLOCK, IMPRISON = 105, 33, 50, 259, 269, 377, 286
CHOICE_BAND, PP = 220, 0x2C
SECOND_MOVE = (FIRST_MOVE[0] + 128, FIRST_MOVE[1])
SHOWN, AFTER = 300, 300
NO_PP, CHOICE, ALL = "no-pp", "choice", "all"   # ALL: on every move, so that none is left
BARS = {"disable": DISABLE, "torment": TORMENT, "taunt": TAUNT, "heal-block": HEAL_BLOCK, "imprison": IMPRISON}
ENCORE = 227   # holds the battler to the move used last: no bar, but what the menu does then
# For two bars at once, and for Imprison, each bar's state is written after a turn of Recover and Splash, as the first would keep the player
# from using Recover for the second: (battler, offset, value), values of one word added up (battle-moves.md, Disable, Torment, Taunt,
# Imprison; battle-moves-2.md, Heal Block).
WRITTEN = {"disable": ((0, 0xA8, RECOVER), (0, 0x88, 3)), "torment": ((0, 0x70, 0x80000000),), "taunt": ((0, 0x88, 0x300),),
           "imprison": ((1, 0x80, 0x2000),), "heal-block": ((0, 0x80, 0x02000000), (0, 0x8C, 0x30000)), NO_PP: (), CHOICE: ()}
# The moves Heal Block bars, and some that heal by another way, which it does not.
HEALS = (105, 135, 156, 208, 234, 235, 236, 256, 273, 303, 355, 361, 456, 461, 71, 73, 138, 217, 275, 392)
PAIRS = tuple(combinations(BARS, 2))
CASES = {**{name: (name,) for name in BARS}, NO_PP: (NO_PP,), CHOICE: (CHOICE,), "encore": ("encore",), **{"+".join(pair): pair for pair in PAIRS},
         **{f"{name}+{last}": (name, last) for name in BARS for last in (NO_PP, CHOICE)}, "choice+no-pp": (CHOICE, NO_PP),
         **{f"heals-{move}": ("heal-block", move) for move in HEALS},
         **{f"all-{name}": (name, ALL) for name in (NO_PP, "taunt", "heal-block")}}


def write(n, edits: dict) -> None:
	for (b, offset), data in edits.items():
		n.write(BATTLERS + BATTLER_SIZE * b + offset, data)


def play(n, name: str, state: str) -> None:
	bars = CASES[name]
	n.load(STATES / state)
	write(n, {**{(b, f): u16(400) for b in (0, 1) for f in (HP, MAX_HP)}, (0, SPEED): u16(99), (1, SPEED): u16(9)})
	written = len(bars) > 1 or "imprison" in bars
	mine = moves(0, RECOVER, TACKLE, SPLASH, SPLASH)
	write(n, {**mine, **moves(1, *[SPLASH if written else ENCORE if bars[0] == "encore" else BARS.get(bars[0], SPLASH)] * 4), (0, HP): u16(200),
	          **({(0, ITEM): u16(CHOICE_BAND)} if CHOICE in bars else {})})
	n.w32(BATTLE_RNG, SEED)
	log.clear()
	touch(n, FIGHT, 40)
	start = n.frame
	touch(n, FIRST_MOVE, 0)
	while n.frame < start + TURN and not any(k == "line" and w[1] == WHAT_WILL and f > start + 60 for f, k, w in log):
		n.run(1)
	n.run(MENU_SETTLES)
	# A Choice item bars what it did not choose, so that the others bar Tackle there; Torment's is the move used last.
	barred = TACKLE if CHOICE in bars else RECOVER
	if name.startswith("heals-"):
		write(n, moves(0, bars[1], TACKLE, SPLASH, SPLASH))
	if ALL in bars:
		write(n, moves(0, *[RECOVER] * 4))
	write(n, {**moves(1, SPLASH, barred if "imprison" in bars else SPLASH, SPLASH, SPLASH)})
	if NO_PP in bars:
		n.write(BATTLERS + PP + (1 if CHOICE in bars else 0), bytes(4 if ALL in bars else 1))
	if written:
		for bar in bars:
			for b, offset, value in WRITTEN.get(bar, ()):
				at = BATTLERS + BATTLER_SIZE * b + offset
				n.w32(at, n.u32(at) | (barred if value == RECOVER else value))
	n.w32(BATTLE_RNG, SEED)
	log.clear()
	touch(n, FIGHT, 40)
	start = n.frame
	touch(n, SECOND_MOVE if CHOICE in bars or "encore" in bars else FIRST_MOVE, 0)
	out = Path.cwd() / ".harness" / "work"
	for shot, wait in enumerate((SHOWN, AFTER)):
		n.run(wait)
		n.run(1, render=1)
		n.screenshot(out / f"barred-{name}-{shot}.png", "both")
		log.append((n.frame, "draws", draws(n)))
		touch(n, (128, 96), 0)
	print("\ncase", name)
	for f, kind, what in log:
		print(f - start, kind, *([f"{what[0]:#x}", what[1]] if kind == "line" else [what]))
	sys.stdout.flush()


def main() -> int:
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	n, state = opened(sys.argv[1], False)
	for name in sys.argv[2:] or CASES:
		play(n, name, state)
	return 0


if __name__ == "__main__":
	sys.exit(main())
