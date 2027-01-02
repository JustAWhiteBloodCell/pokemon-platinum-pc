#!/usr/bin/env python3
"""What a held item says and when (docs/design/battle-view.md, Held items): a wild single battle, with the item, the HP and the
generator written in memory. Printed for each turn: the lines, the sounds and both battlers' HP by frame from the choice. The
`lock-` cases then pick the second move, to see whether the Choice item bars it (line 911).

	run.sh tools/harness/view_battle_held.py ROM [CASE...]

Interpreter. Prints numbers only."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import CONDITION, FEMALE_FOE, MALE, u32  # noqa: E402
from battle_doubles import ABILITY, HP, ITEM, MAX_HP, SPEED, TYPES, u16  # noqa: E402
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS, STATES  # noqa: E402
from view_battle_barred import FIGHT, FIRST_MOVE, SECOND_MOVE, SEED  # noqa: E402
from view_battle_scene import MENU_SETTLES  # noqa: E402
from view_battle_stages import log, opened, SPLASH  # noqa: E402
from view_battle_unsaid import TACKLE, touch, turn, WILD, WILD_MENU  # noqa: E402

CLAW, STATUS, PP, SECOND = 0x3CC, 0x6C, 0x2C, 0x0E   # the claw draws' place is from the first battler's start
WATER_GUN, GROWL, MUD_SLAP, CLOSE_COMBAT = 55, 45, 189, 370
FIRE, POISON = 10, 3
RUNS, RUN_BUTTON = -1, (128, 178)   # the bottom screen's Run
CHOICE_BAND, ASKED = 220, 200   # the frames to watch after the second pick
LOW, HALF = {(0, HP): u16(50)}, {(0, HP): u16(100)}
# Per case: the player's move, the foe's, the items, what else is written.
CASES = {"claw": (TACKLE, SPLASH, (217, 0), {(0, CLAW): u16(0), (0, SPEED): u16(5)}), "claw-faster": (TACKLE, SPLASH, (217, 0), {(0, CLAW): u16(0)}),
         "claw-foe": (TACKLE, TACKLE, (0, 217), {(0, CLAW): u16(1) + u16(0)}), "sash": (TACKLE, SPLASH, (0, 275), {(1, HP): u16(5), (1, MAX_HP): u16(5)}),
         "sash-mine": (SPLASH, TACKLE, (275, 0), {(0, HP): u16(5), (0, MAX_HP): u16(5)}),
         "weakens": (WATER_GUN, SPLASH, (0, 185), {(1, TYPES): bytes([FIRE] * 2)}), "weakens-mine": (SPLASH, WATER_GUN, (185, 0), {(0, TYPES): bytes([FIRE] * 2)}),
         "leftovers": (SPLASH, SPLASH, (234, 0), HALF), "leftovers-foe": (TACKLE, SPLASH, (0, 234), {}), "bell": (TACKLE, SPLASH, (253, 0), HALF),
         "orb": (TACKLE, SPLASH, (270, 0), {}), "sludge": (SPLASH, SPLASH, (281, 0), {}), "barb": (SPLASH, SPLASH, (288, 0), {}),
         "toxic": (SPLASH, SPLASH, (272, 0), {}), "flame": (SPLASH, SPLASH, (273, 0), {}), "toxic-foe": (SPLASH, SPLASH, (0, 272), {}),
         "liechi": (SPLASH, SPLASH, (201, 0), LOW), "liechi-hit": (SPLASH, TACKLE, (201, 0), {(0, HP): u16(52)}), "starf": (SPLASH, SPLASH, (207, 0), LOW),
         "lansat": (SPLASH, SPLASH, (206, 0), LOW), "figy": (SPLASH, SPLASH, (159, 0), HALF), "mago": (SPLASH, SPLASH, (161, 0), HALF),
         "herb": (SPLASH, GROWL, (214, 0), {}), "herb-own": (CLOSE_COMBAT, SPLASH, (214, 0), {}), "leppa": (TACKLE, SPLASH, (154, 0), {(0, PP): bytes([1])}),
         "rock": (TACKLE, TACKLE, (221, 0), {}),
         "lock-used": (TACKLE, SPLASH, (CHOICE_BAND, 0), {}), "lock-asleep": (TACKLE, SPLASH, (CHOICE_BAND, 0), {(0, STATUS): bytes([4, 0, 0, 0])}),
         "lock-missed": (MUD_SLAP, 19, (CHOICE_BAND, 0), {(0, SPEED): u16(5)}), "lock-trick": (271, SPLASH, (0, CHOICE_BAND), {}),
         "lock-tricked": (271, SPLASH, (CHOICE_BAND, 0), {}), "lock-metronome": (118, SPLASH, (CHOICE_BAND, 0), {}),
         "lock-metronome-same": (118, SPLASH, (CHOICE_BAND, 0), {}), "lock-same": (TACKLE, SPLASH, (CHOICE_BAND, 0), {}),
         "lock-tricked-after": (TACKLE, 271, (0, CHOICE_BAND), {}), "lock-klutz": (TACKLE, SPLASH, (CHOICE_BAND, 0), {(0, ABILITY): bytes([103])}),
         "lock-spent": (TACKLE, SPLASH, (CHOICE_BAND, 0), {}),
         "bell-fell": (TACKLE, SPLASH, (253, 0), {**HALF, (1, HP): u16(9)}), "orb-fell": (TACKLE, SPLASH, (270, 0), {(1, HP): u16(5)}),
         "orb-both": (TACKLE, SPLASH, (270, 0), {(0, HP): u16(9), (1, HP): u16(5)}), "orb-falls": (TACKLE, SPLASH, (270, 0), {(0, HP): u16(9)}),
         "orb-strikes": (154, SPLASH, (270, 0), {}), "sash-strikes": (154, SPLASH, (0, 275), {(1, HP): u16(5), (1, MAX_HP): u16(5)}),
         "sludge-falls": (SPLASH, SPLASH, (281, 0), {(0, HP): u16(9)}), "super-orb": (WATER_GUN, SPLASH, (270, 0), {(1, TYPES): bytes([10, 10])}),
         "taken-knock": (282, SPLASH, (0, 234), {}), "taken-knock-mine": (SPLASH, 282, (234, 0), {}), "taken-sticky": (282, SPLASH, (0, 234), {(1, ABILITY): bytes([60])}),
         "taken-sitrus": (450, SPLASH, (0, 158), LOW), "taken-mine": (SPLASH, 365, (155, 0), {(1, HP): u16(50)}), "taken-full": (450, SPLASH, (0, 158), {}),
         "taken-cheri": (450, SPLASH, (0, 149), {(0, STATUS): bytes([0x40, 0, 0, 0])}), "taken-rawst": (450, SPLASH, (0, 152), {(0, STATUS): bytes([0x10, 0, 0, 0])}), "taken-liechi": (450, SPLASH, (0, 201), {}), "taken-leppa": (450, SPLASH, (0, 154), {(0, PP): bytes([1])}),
         "taken-lansat": (450, SPLASH, (0, 206), {}), "taken-mago": (450, SPLASH, (0, 161), LOW), "taken-fell": (450, SPLASH, (0, 158), {**LOW, (1, HP): u16(5)}),
         "taken-knock-fell": (282, SPLASH, (0, 234), {(1, HP): u16(2)}), "taken-bite-sticky": (450, SPLASH, (0, 158), {(1, ABILITY): bytes([60])})}
LOVE = {**MALE, **FEMALE_FOE}
CASES.update({
	"custap": (TACKLE, SPLASH, (210, 0), {**LOW, (0, SPEED): u16(5)}), "custap-faster": (TACKLE, SPLASH, (210, 0), LOW), "micle": (SPLASH, SPLASH, (209, 0), LOW),
	"enigma": (SPLASH, WATER_GUN, (208, 0), {(0, TYPES): bytes([FIRE] * 2)}), "jaboca": (SPLASH, TACKLE, (211, 0), {}), "jaboca-foe": (TACKLE, SPLASH, (0, 211), {}),
	"rowap": (SPLASH, WATER_GUN, (212, 0), {}), "jaboca-falls": (SPLASH, TACKLE, (211, 0), {(1, HP): u16(9)}), "jaboca-last": (SPLASH, TACKLE, (211, 0), {(0, HP): u16(2)}),
	"love-herb": (SPLASH, 213, (219, 0), LOVE), "love-herb-foe": (213, SPLASH, (0, 219), LOVE), "knot": (SPLASH, 213, (280, 0), LOVE),
	"knot-foe": (213, SPLASH, (0, 280), LOVE), "power-dig": (91, SPLASH, (271, 0), {}), "power-solar": (76, SPLASH, (271, 0), {}),
	"power-fly-foe": (SPLASH, 19, (0, 271), {}), "tail": (TACKLE, TACKLE, (279, 0), {}),
	"run-ball": (RUNS, SPLASH, (228, 0), {(0, SPEED): u16(5)}), "run-ball-faster": (RUNS, SPLASH, (228, 0), {}), "run-ball-held": (RUNS, SPLASH, (228, 0), {(0, CONDITION): u32(0x4000000)}),
	"run-away": (RUNS, SPLASH, (0, 0), {(0, SPEED): u16(5), (0, ABILITY): bytes([50])}), "run-away-ball": (RUNS, SPLASH, (228, 0), {(0, SPEED): u16(5), (0, ABILITY): bytes([50])}),
	"run": (RUNS, SPLASH, (0, 0), {})})


def tell(name: str, start: int) -> None:
	print("\ncase", name)
	for f, kind, what in log:
		if f >= start:
			print(f - start, kind, *([what[1]] if kind == "line" else [what]))


def run_away(n, extra: dict) -> int:
	"""The player runs; returns the frame of the press."""
	for (b, offset), data in extra.items():
		n.write(BATTLERS + BATTLER_SIZE * b + offset, data)
	n.w32(BATTLE_RNG, SEED)
	start = n.frame
	touch(n, RUN_BUTTON, 400)
	return start


def play(n, name: str) -> None:
	mine, theirs, items, extra = CASES[name]
	n.load(STATES / WILD)
	n.run(WILD_MENU)
	values = {**{(b, f): u16(200) for b in (0, 1) for f in (HP, MAX_HP)}, (0, SPEED): u16(99), (1, SPEED): u16(9),
	          **{(b, ABILITY): bytes([0]) for b in (0, 1)}, **{(b, TYPES): bytes(2) for b in (0, 1)},
	          **{(b, ITEM): u16(item) for b, item in enumerate(items)}, **extra}
	log.clear()
	tell(name, run_away(n, values) if mine == RUNS else turn(n, mine, theirs, values))
	if name.startswith("lock-"):
		n.run(MENU_SETTLES)
		n.write(BATTLERS + SECOND, u16(SPLASH))
		n.w32(BATTLE_RNG, SEED)
		log.clear()
		touch(n, FIGHT, 40)
		start = n.frame
		if name == "lock-spent":
			n.write(BATTLERS + PP + 1, bytes([0]))
		touch(n, FIRST_MOVE if name.endswith("-same") else SECOND_MOVE, ASKED)
		tell(f"{name}, the second move", start)
	sys.stdout.flush()


def main() -> int:
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	n, _ = opened(sys.argv[1], False)
	for name in sys.argv[2:] or CASES:
		play(n, name)
	return 0


if __name__ == "__main__":
	sys.exit(main())
