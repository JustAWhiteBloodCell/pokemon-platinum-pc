"""battle_turns.py's cases of a move that takes the target's held item (battle-moves-3.md, Knock Off; Bug Bite and Pluck). The record
carries no item, so each item is one whose effect shows in a later turn, or the user's state shows what it ate."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, Case, CONDITION, HELD_ITEM, HP, LONG, MAX_HP, player_move, SPEED, STATUS, u16, u32, WILD  # noqa: E402
from battle_cases_held import DECOY, SPLASH, STRONG_BOTH, TACKLE  # noqa: E402
from battle_cases_immune import foe, seed  # noqa: E402

CASES: dict[str, Case] = {}
KNOCK_OFF, BUG_BITE, PLUCK, TRICK = 282, 450, 365, 271
LEFTOVERS, SASH = 234, 275
STICKY_HOLD, KLUTZ, MOLD_BREAKER = bytes([60]), bytes([103]), bytes([104])
PARALYSED, BURNED, CONFUSED = u32(0x40), u32(0x10), u32(3)
HURT = {(0, HP): u16(60)}


def add(kind: str, base: int, items: dict, seeds: int = 2, turns: int = 3) -> None:
	"""name: (the player's move, the wild one's, edits)"""
	CASES.update({f"{kind}-{name}-{k}": Case(WILD, seed(base, i, k), None, turns, {
		**LONG, **STRONG_BOTH, **foe(theirs), **player_move(mine), **edits}, settle=1000, closing=True)
		for i, (name, (mine, theirs, edits)) in enumerate(items.items()) for k in range(seeds)})


def theirs(item: int, **more) -> dict:
	return {(1, HELD_ITEM): u16(item)}


add("taken-knock", 0x73000000, {
	"leftovers": (KNOCK_OFF, SPLASH, theirs(LEFTOVERS)), "control": (TACKLE, SPLASH, theirs(LEFTOVERS)),
	"sticky": (KNOCK_OFF, SPLASH, {**theirs(LEFTOVERS), (1, ABILITY): STICKY_HOLD}),
	"sticky-breaker": (KNOCK_OFF, SPLASH, {**theirs(LEFTOVERS), (1, ABILITY): STICKY_HOLD, (0, ABILITY): MOLD_BREAKER}),
	"decoy": (KNOCK_OFF, SPLASH, {**theirs(LEFTOVERS), **DECOY}), "foe": (SPLASH, KNOCK_OFF, {(0, HELD_ITEM): u16(LEFTOVERS)}),
	"half": (KNOCK_OFF, SPLASH, {**theirs(158), (1, HP): u16(101)}), "sash": (KNOCK_OFF, SPLASH, {**theirs(SASH), (1, MAX_HP): u16(5), (1, HP): u16(5)}),
	"weakens": (KNOCK_OFF, SPLASH, theirs(198)), "fells": (KNOCK_OFF, SPLASH, {**theirs(LEFTOVERS), (1, HP): u16(1)}),
	"trick": (TRICK, KNOCK_OFF, {(0, HELD_ITEM): u16(217), **theirs(LEFTOVERS), (0, SPEED): u16(5), (0, HP): u16(150)}),
	"trick-none": (TRICK, KNOCK_OFF, {**theirs(LEFTOVERS), (0, SPEED): u16(5), (0, HP): u16(150)}),
	"mine-too": (KNOCK_OFF, KNOCK_OFF, {(0, HELD_ITEM): u16(LEFTOVERS), **theirs(LEFTOVERS)})})
add("taken-bite", 0x73100000, {
	"sitrus": (BUG_BITE, SPLASH, {**theirs(158), **HURT}), "sitrus-full": (BUG_BITE, SPLASH, theirs(158)),
	"oran": (PLUCK, SPLASH, {**theirs(155), **HURT}), "cheri": (BUG_BITE, SPLASH, {**theirs(149), (0, STATUS): PARALYSED}),
	"lum": (BUG_BITE, SPLASH, {**theirs(157), (0, STATUS): BURNED, (0, CONDITION): CONFUSED}),
	"persim": (BUG_BITE, SPLASH, {**theirs(156), (0, CONDITION): CONFUSED}),
	"leppa": (BUG_BITE, SPLASH, {**theirs(154), (0, 0x2D): bytes([0])}), "occa": (BUG_BITE, SPLASH, theirs(184)),
	"chilan-tackle": (TACKLE, SPLASH, theirs(200)), "liechi": (BUG_BITE, SPLASH, theirs(201)), "salac": (BUG_BITE, SPLASH, theirs(203)),
	"lansat": (BUG_BITE, SPLASH, theirs(206)), "starf": (BUG_BITE, SPLASH, theirs(207)),
	**{f"taste-{item}": (BUG_BITE, SPLASH, {**theirs(item), (0, HP): u16(150)}) for item in range(159, 164)},
	"leftovers": (BUG_BITE, SPLASH, theirs(LEFTOVERS)), "razz": (BUG_BITE, SPLASH, theirs(164)),
	"klutz": (BUG_BITE, SPLASH, {**theirs(158), **HURT, (0, ABILITY): KLUTZ}),
	"sticky": (BUG_BITE, SPLASH, {**theirs(158), **HURT, (1, ABILITY): STICKY_HOLD}),
	"decoy": (BUG_BITE, SPLASH, {**theirs(158), **HURT, **DECOY}), "half": (BUG_BITE, SPLASH, {**theirs(158), **HURT, (1, HP): u16(101)}),
	"fells": (BUG_BITE, SPLASH, {**theirs(158), **HURT, (1, HP): u16(1)}),
	"foe": (SPLASH, BUG_BITE, {(0, HELD_ITEM): u16(158), (1, HP): u16(60)}),
	"foe-half": (SPLASH, PLUCK, {(0, HELD_ITEM): u16(158), (1, HP): u16(60), (0, HP): u16(101)})})
