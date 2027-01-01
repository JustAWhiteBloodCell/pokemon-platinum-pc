"""battle_turns.py's cases of what a held item does in a battle (battle-moves.md, Held items). The item is written into the battler's word
at +0x78; who holds it is the player's Pokemon in `held-`, and the wild one in `heldfoe-`."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (ABILITY, Case, CONDITION, HELD_ITEM, HP, LONG, player_move, SPEED, STATUS, SUBSTITUTE_HP, TRAINER, TYPES, u16, u32,  # noqa: E402
                         WILD)
from battle_cases_immune import foe, seed  # noqa: E402

CASES: dict[str, Case] = {}
SPLASH, TACKLE, WATER_GUN, EMBER, SWIFT, ROCK_SLIDE, GROWL = 150, 33, 55, 52, 129, 157, 45
NORMAL, FLYING, POISON, ROCK, FIRE, WATER, STEEL, GHOST = 0, 2, 3, 5, 10, 11, 8, 7
HALF = 100   # of the 200 HP that LONG gives
STRONG_BOTH = {(b, stat): u16(100) for b in (0, 1) for stat in (0x02, 0x08)}   # Attack and Sp. Atk, so that a fifth more shows


def add(kind: str, base: int, items: dict, seeds: int = 2, turns: int = 2) -> None:
	"""name: (the holder, the item, the player's move, the wild one's, edits)"""
	CASES.update({f"{kind}-{name}-{k}": Case(WILD, seed(base, i, k), None, turns, {
		**LONG, **STRONG_BOTH, **foe(theirs), **player_move(mine), (who, HELD_ITEM): u16(item), **edits})
		for i, (name, (who, item, mine, theirs, edits)) in enumerate(items.items()) for k in range(seeds)})


# The items that strengthen a type, each with a move of its type, and some with another's.
OF_TYPE = {404: (222, 308), 232: (233, 313), 89: (237, 305), 88: (238, 309, 315), 22: (239, 301, 318), 44: (240, 312), 2: (241, 303),
           84: (242, 300), 55: (243, 299, 254, 317), 17: (244, 306), 40: (245, 304), 181: (246, 302), 247: (247, 310), 93: (248, 307, 314),
           52: (249, 298), 225: (250, 311), 33: (251,)}
add("held-type", 0x70000000, {f"{item}-{move}": (0, item, move, SPLASH, {(1, TYPES): bytes([FLYING if move == 40 else NORMAL] * 2)})
                              for move, items in OF_TYPE.items() for item in items if move != 247}, seeds=1)
add("held-type", 0x70100000, {"ghost-247": (0, 247, 247, SPLASH, {(1, TYPES): bytes([ROCK] * 2)}), "ghost-310": (0, 310, 247, SPLASH, {
	(1, TYPES): bytes([ROCK] * 2)}), "other-243": (0, 243, TACKLE, SPLASH, {}), "other-251": (0, 251, WATER_GUN, SPLASH, {}),
	"foe-243": (1, 243, SPLASH, WATER_GUN, {})})
# Power by the kind of the move or by the chart; the Choice items' stats, by their kind and the other.
add("held-power", 0x70200000, {
	"band": (0, 266, TACKLE, SPLASH, {}), "band-special": (0, 266, SWIFT, SPLASH, {}), "glasses": (0, 267, SWIFT, SPLASH, {}),
	"glasses-physical": (0, 267, TACKLE, SPLASH, {}), "belt": (0, 268, WATER_GUN, SPLASH, {(1, TYPES): bytes([FIRE] * 2)}),
	"belt-plain": (0, 268, WATER_GUN, SPLASH, {}), "choice-band": (0, 220, TACKLE, SPLASH, {}), "choice-band-special": (0, 220, SWIFT, SPLASH, {}),
	"specs": (0, 297, SWIFT, SPLASH, {}), "specs-physical": (0, 297, TACKLE, SPLASH, {}), "life-orb": (0, 270, TACKLE, SPLASH, {}),
	"life-orb-status": (0, 270, GROWL, SPLASH, {}), "life-orb-guard": (0, 270, TACKLE, SPLASH, {(0, ABILITY): bytes([98])}),
	"metronome": (0, 277, TACKLE, SPLASH, {})}, turns=4)
# Chances: critical hits, accuracy, a flinch.
add("held-chance", 0x70300000, {
	"lens": (0, 232, TACKLE, SPLASH, {}), "claw": (0, 326, TACKLE, SPLASH, {}), "powder": (1, 213, TACKLE, SPLASH, {}),
	"incense": (1, 255, TACKLE, SPLASH, {}), "wide": (0, 265, ROCK_SLIDE, SPLASH, {}), "zoom-last": (0, 276, ROCK_SLIDE, SPLASH, {(0, SPEED): u16(5)}),
	"zoom-first": (0, 276, ROCK_SLIDE, SPLASH, {}), "kings-rock": (0, 221, TACKLE, TACKLE, {}), "fang": (0, 327, TACKLE, TACKLE, {}),
	"kings-rock-special": (0, 221, WATER_GUN, TACKLE, {}), "kings-rock-bite": (0, 221, 44, TACKLE, {}),
	"focus-band": (1, 230, 89, SPLASH, {(1, HP): u16(5)})}, seeds=6, turns=3)
# The order of a turn.
add("held-order", 0x70400000, {
	"quick": (0, 217, TACKLE, TACKLE, {(0, SPEED): u16(5)}), "quick-foe": (1, 217, TACKLE, TACKLE, {(0, SPEED): u16(300)}),
	"scarf": (0, 287, TACKLE, TACKLE, {(0, SPEED): u16(10), (1, SPEED): u16(12)}), "scarf-tie": (0, 287, TACKLE, TACKLE, {(0, SPEED): u16(10), (1, SPEED): u16(15)}),
	"brace": (0, 215, TACKLE, TACKLE, {(0, SPEED): u16(20), (1, SPEED): u16(12)}), "ball": (0, 278, TACKLE, TACKLE, {(0, SPEED): u16(20), (1, SPEED): u16(12)}),
	"weight": (0, 289, TACKLE, TACKLE, {(0, SPEED): u16(20), (1, SPEED): u16(12)}), "tail": (0, 279, TACKLE, TACKLE, {})}, seeds=4, turns=4)
# The turn's end, and after a hit.
add("held-end", 0x70500000, {
	"leftovers": (0, 234, SPLASH, SPLASH, {(0, HP): u16(HALF)}), "leftovers-full": (0, 234, SPLASH, SPLASH, {}), "leftovers-foe": (1, 234, TACKLE, SPLASH, {}),
	"sludge-poison": (0, 281, SPLASH, SPLASH, {(0, HP): u16(HALF), (0, TYPES): bytes([POISON] * 2)}), "sludge": (0, 281, SPLASH, SPLASH, {}),
	"bell": (0, 253, TACKLE, SPLASH, {(0, HP): u16(HALF)}), "toxic-orb": (0, 272, SPLASH, SPLASH, {}), "flame-orb": (0, 273, SPLASH, SPLASH, {}),
	"barb": (0, 288, SPLASH, SPLASH, {}), "sash": (1, 275, 89, SPLASH, {(1, HP): u16(5), (1, 0x50): u16(5)}),
	"herb": (0, 214, SPLASH, GROWL, {}), "soothe": (0, 218, TACKLE, TACKLE, {}), "everstone": (0, 229, TACKLE, TACKLE, {})}, turns=3)
# Berries: those that heal a share, those that raise a stat at a quarter of the HP, and those that weaken a hit of their type.
LOW = {(0, HP): u16(50)}
add("held-berry", 0x70600000, {**{f"{item}": (0, item, SPLASH, SPLASH, {(0, HP): u16(90)}) for item in range(159, 164)},
                               **{f"{item}": (0, item, SPLASH, SPLASH, LOW) for item in range(201, 209)},
                               "micle": (0, 209, SPLASH, SPLASH, LOW), "custap": (0, 210, TACKLE, TACKLE, {**LOW, (0, SPEED): u16(5)}),
                               "leppa": (0, 154, SPLASH, SPLASH, {(0, 0x2C): bytes([1, 0, 0, 0])})}, seeds=1, turns=3)
RESISTED = {184: (52, STEEL), 185: (55, FIRE), 186: (84, FLYING), 187: (22, ROCK), 188: (181, FLYING), 189: (2, ROCK), 190: (40, 12), 191: (89, FIRE),
            192: (17, 12), 193: (93, POISON), 194: (404, 12), 195: (88, FIRE), 196: (247, GHOST), 197: (225, 16), 198: (44, GHOST), 199: (232, ROCK),
            200: (33, NORMAL)}
add("held-resist", 0x70700000, {**{f"{item}": (0, item, SPLASH, move, {(0, TYPES): bytes([types] * 2)}) for item, (move, types) in RESISTED.items()},
                                "plain": (0, 185, SPLASH, WATER_GUN, {})}, seeds=1)
# Where two rules meet: the item's place beside an ability, a substitute, a last hit, several strikes, and what stops it.
TECHNICIAN, BLAZE, THICK_FAT, KLUTZ, MAGIC_GUARD, MARVEL, GUTS = 101, 66, 47, 103, 98, 63, 62
FURY_ATTACK, LEECH_SEED, CLOSE_COMBAT, DOUBLE_EDGE, FEINT_ATTACK = 31, 73, 370, 38, 185
ODD = {(b, stat): u16(117) for b in (0, 1) for stat in (0x02, 0x08)}   # so that a rule's place shows in what is cut off
DECOY = {(1, CONDITION): u32(0x01000000), (1, SUBSTITUTE_HP): u16(150)}
LAST = {(1, HP): u16(5)}
add("holds-power", 0x71000000, {
	"technician-type": (0, 249, EMBER, SPLASH, {**ODD, (0, ABILITY): bytes([TECHNICIAN])}), "technician-edge": (0, 251, SWIFT, SPLASH, {**ODD, (0, ABILITY): bytes([TECHNICIAN])}),
	"technician-band": (0, 266, TACKLE, SPLASH, {**ODD, (0, ABILITY): bytes([TECHNICIAN])}), "blaze": (0, 249, EMBER, SPLASH, {**ODD, (0, ABILITY): bytes([BLAZE]), (0, HP): u16(60)}),
	"fat": (0, 249, EMBER, SPLASH, {**ODD, (1, ABILITY): bytes([THICK_FAT])}), "guts": (0, 220, TACKLE, SPLASH, {**ODD, (0, ABILITY): bytes([GUTS]), (0, STATUS): u32(0x08)}),
	"belt-half": (0, 268, WATER_GUN, SPLASH, {**ODD, (1, TYPES): bytes([FIRE, WATER])}), "belt-four": (0, 268, WATER_GUN, SPLASH, {**ODD, (1, TYPES): bytes([FIRE, ROCK])}),
	"klutz": (0, 251, TACKLE, SPLASH, {**ODD, (0, ABILITY): bytes([KLUTZ])})}, turns=3)
add("holds-orb", 0x71100000, {
	"last": (0, 270, TACKLE, SPLASH, LAST), "falls": (0, 270, TACKLE, TACKLE, {(0, HP): u16(15)}), "falls-slower": (0, 270, TACKLE, TACKLE, {(0, HP): u16(40), (0, SPEED): u16(5)}),
	"decoy": (0, 270, TACKLE, SPLASH, DECOY), "strikes": (0, 270, FURY_ATTACK, SPLASH, {}), "recoil": (0, 270, DOUBLE_EDGE, SPLASH, {}),
	"miss": (0, 270, ROCK_SLIDE, SPLASH, {}), "fixed": (0, 270, 49, SPLASH, {})}, turns=2)
add("holds-bell", 0x71200000, {
	"last": (0, 253, TACKLE, SPLASH, {**LAST, (0, HP): u16(HALF)}), "decoy": (0, 253, TACKLE, SPLASH, {**DECOY, (0, HP): u16(HALF)}),
	"strikes": (0, 253, FURY_ATTACK, SPLASH, {(0, HP): u16(HALF)}), "small": (0, 253, TACKLE, SPLASH, {(0, HP): u16(HALF), (0, 0x02): u16(8)})}, turns=2)
add("holds-flinch", 0x71300000, {
	"rock": (0, 221, TACKLE, TACKLE, {}), "strikes": (0, 221, FURY_ATTACK, TACKLE, {}), "own": (0, 221, 44, TACKLE, {}), "decoy": (0, 221, TACKLE, TACKLE, DECOY),
	"last": (0, 221, TACKLE, TACKLE, LAST), "foe": (1, 221, TACKLE, TACKLE, {(0, SPEED): u16(5)}), "focus": (0, 221, TACKLE, TACKLE, {(1, ABILITY): bytes([39])})}, seeds=5, turns=4)
add("holds-hang", 0x71400000, {
	"band": (1, 230, TACKLE, SPLASH, LAST), "band-plain": (1, 230, TACKLE, SPLASH, {}), "band-strikes": (1, 230, FURY_ATTACK, SPLASH, LAST)}, seeds=10, turns=3)
add("holds-sash", 0x71500000, {
	"plain": (1, 275, TACKLE, SPLASH, {}), "strikes": (1, 275, FURY_ATTACK, SPLASH, {(1, HP): u16(5), (1, 0x50): u16(5)}),
	"hurt": (1, 275, TACKLE, SPLASH, LAST), "fixed": (1, 275, 49, SPLASH, {(1, HP): u16(15), (1, 0x50): u16(15)})}, turns=3)
add("holds-resist", 0x71600000, {
	"decoy": (1, 185, WATER_GUN, SPLASH, {**DECOY, (1, TYPES): bytes([FIRE] * 2)}), "belt": (1, 185, WATER_GUN, SPLASH, {**ODD, (1, TYPES): bytes([FIRE] * 2)}),
	"strikes": (1, 200, FURY_ATTACK, SPLASH, ODD), "klutz": (1, 185, WATER_GUN, SPLASH, {(1, TYPES): bytes([FIRE] * 2), (1, ABILITY): bytes([KLUTZ])}),
	"four": (1, 185, WATER_GUN, SPLASH, {**ODD, (1, TYPES): bytes([FIRE, ROCK])})}, seeds=3, turns=2)
add("holds-end", 0x71700000, {
	"leftovers-klutz": (0, 234, SPLASH, SPLASH, {(0, HP): u16(HALF), (0, ABILITY): bytes([KLUTZ])}), "leftovers-poison": (0, 234, SPLASH, SPLASH, {(0, HP): u16(HALF), (0, STATUS): u32(0x08)}),
	"leftovers-blocked": (0, 234, SPLASH, 377, {(0, HP): u16(HALF)}), "leftovers-low": (0, 234, SPLASH, SPLASH, {(0, HP): u16(5), (0, STATUS): u32(0x08)}),
	"sludge-guard": (0, 281, SPLASH, SPLASH, {(0, ABILITY): bytes([MAGIC_GUARD])}), "sludge-falls": (0, 281, SPLASH, SPLASH, {(0, HP): u16(20)}),
	"barb-guard": (0, 288, SPLASH, SPLASH, {(0, ABILITY): bytes([MAGIC_GUARD])}), "barb-falls": (0, 288, SPLASH, SPLASH, {(0, HP): u16(20)}),
	"barb-foe-falls": (1, 288, SPLASH, SPLASH, {(1, HP): u16(20)}), "toxic-steel": (0, 272, SPLASH, SPLASH, {(0, TYPES): bytes([STEEL] * 2)}),
	"toxic-immune": (0, 272, SPLASH, SPLASH, {(0, ABILITY): bytes([17])}), "flame-veil": (0, 273, SPLASH, SPLASH, {(0, ABILITY): bytes([41])}),
	"flame-fire": (0, 273, SPLASH, SPLASH, {(0, TYPES): bytes([FIRE] * 2)}), "flame-poisoned": (0, 273, SPLASH, SPLASH, {(0, STATUS): u32(0x08)}),
	"flame-guard": (0, 273, 219, SPLASH, {})}, seeds=1, turns=3)
add("holds-berry", 0x71800000, {
	"any": (0, 207, SPLASH, SPLASH, LOW), "hit": (0, 201, SPLASH, TACKLE, {(0, HP): u16(60)}), "taste-hit": (0, 160, SPLASH, TACKLE, {(0, HP): u16(115)}),
	"taste-disliked": (0, 161, SPLASH, TACKLE, {(0, HP): u16(115)}), "herb-own": (0, 214, CLOSE_COMBAT, SPLASH, {}), "foe": (1, 203, TACKLE, TACKLE, {(1, HP): u16(80)}),
	"klutz": (0, 158, SPLASH, SPLASH, {**LOW, (0, ABILITY): bytes([KLUTZ])})}, seeds=5, turns=2)
add("holds-order", 0x71900000, {
	"quick": (0, 217, TACKLE, TACKLE, {(0, SPEED): u16(5)}), "quick-foe": (1, 217, TACKLE, TACKLE, {(0, SPEED): u16(300)}),
	"quick-tie": (0, 217, TACKLE, TACKLE, {(0, SPEED): u16(50), (1, SPEED): u16(50)}), "quick-both": (0, 217, TACKLE, TACKLE, {(0, SPEED): u16(5), (1, HELD_ITEM): u16(217)}),
	"quick-first": (0, 217, TACKLE, 98, {(0, SPEED): u16(5)})}, seeds=5, turns=6)
add("holds-aim", 0x71A00000, {
	"wide-powder": (0, 265, ROCK_SLIDE, SPLASH, {(1, HELD_ITEM): u16(213)}), "wide-low": (0, 265, 95, SPLASH, {}), "powder-low": (1, 213, 95, SPLASH, {})}, seeds=8, turns=1)
# The foe's last hit when its trainer has another: what the items do after a move that fells it.
NEXT = {"orb": (270, TACKLE, {}), "bell": (253, TACKLE, {(0, HP): u16(190)}), "herb": (214, CLOSE_COMBAT, {}), "leftovers": (234, TACKLE, {(0, HP): u16(190)}),
        "recoil": (270, DOUBLE_EDGE, {}), "none": (0, TACKLE, {(0, HP): u16(190)})}
CASES.update({f"holds-next-{name}-{k}": Case(TRAINER, seed(0x71B00000, i, k), None, 2, {
	**LONG, **STRONG_BOTH, **foe(SPLASH), **player_move(move), **LAST, (0, HELD_ITEM): u16(item), **edits},
	switch="enemy", flags=0, player_hp=(200, 200), reserves=((390, (SPLASH,)),))
	for i, (name, (item, move, edits)) in enumerate(NEXT.items()) for k in range(2)})
MOVES_AT, PP_AT = 0x0C, 0x2C
# A foe with a Choice item and four moves to choose from: which it uses after the first, and its draws.
CASES.update({f"holds-lock-{name}-{k}": Case(TRAINER if k % 2 else WILD, seed(0x71C00000, i, k), None, 4, {
	**LONG, **STRONG_BOTH, **player_move(SPLASH), **foe(TACKLE), (1, MOVES_AT): b"".join(u16(m) for m in (TACKLE, SPLASH, 45, 39)),
	(1, PP_AT): bytes([30] * 4), (1, HELD_ITEM): u16(item), **edits}, flags=0 if k % 2 else None)
	for i, (name, (item, edits)) in enumerate({"band": (220, {}), "scarf": (287, {}), "klutz": (220, {(1, ABILITY): bytes([103])}), "none": (0, {}),
		"spent": (220, {(1, PP_AT): bytes([1] * 4)})}.items()) for k in range(4)})
add("holds-sharp", 0x72000000, {"lens": (0, 232, TACKLE, SPLASH, {}), "claw": (0, 326, TACKLE, SPLASH, {}), "foe": (1, 232, SPLASH, TACKLE, {})}, seeds=8, turns=5)
add("holds-effort", 0x71D00000, {str(item): (0, item, TACKLE, SPLASH, {(1, HP): u16(1)}) for item in (0, 215, 289, 290, 291, 292, 293, 294)}, seeds=1, turns=3)
add("holds-orb-falls-idle", 0x71E00000, {"own": (0, 270, TACKLE, SPLASH, {(0, HP): u16(15)}), "foe": (1, 270, SPLASH, TACKLE, {(1, HP): u16(15), (1, SPEED): u16(250)})})
# What an item does after a faint comes late: a wild battle's record then waits for its end.
CASES = {name: case._replace(closing=True) if case.state == WILD else case for name, case in CASES.items()}
CASES.update({f"holds-orb-falls-on-{name}-{k}": Case("two-wild-interp.dst", seed(0x71F00000, i, k), None, 2, {
	**LONG, **STRONG_BOTH, **player_move(TACKLE), **foe(theirs), (0, HELD_ITEM): u16(270), (0, HP): u16(15), **edits}, switch="faint")
	for i, (name, (theirs, edits)) in enumerate({"splash": (SPLASH, {}), "tackle": (TACKLE, {}), "slower": (TACKLE, {(0, SPEED): u16(5), (0, HP): u16(40)})}.items())
	for k in range(2)})
# The holder falls to its own item and the foe's move is still to come.
CASES.update({name: case._replace(settle=850) for name, case in CASES.items() if ("orb-falls" in name or "-falls-0" in name) and case.switch != "faint"})
