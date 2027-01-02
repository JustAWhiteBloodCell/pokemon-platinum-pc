"""battle_turns.py's cases of the held items that act for a species, at a turn count, in the order of a turn or on what traps (battle-moves.md,
Held items). Who holds the item is in the row."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (ABILITY, Case, CONDITION, FEMALE_FOE, HELD_ITEM, HP, LONG, MALE, player_move, SPEED, TRAINER, TYPES, u16, u32, WILD)  # noqa: E402
from battle_cases_immune import foe, seed  # noqa: E402

CASES: dict[str, Case] = {}
SPLASH, TACKLE, WATER_GUN, SWIFT, ROCK_SLIDE = 150, 33, 55, 129, 157
NORMAL, GROUND, GHOST, FIRE, WATER, GRASS, ICE, DRAGON = 0, 4, 7, 10, 11, 12, 15, 16
HALF = 100   # of the 200 HP that LONG gives
KLUTZ, GLUTTONY, STALL, MAGIC_GUARD = 103, 82, 100, 98
SPECIES, FULL = 0x00, 0x50
STRONG_BOTH = {(b, stat): u16(100) for b in (0, 1) for stat in (0x02, 0x08)}   # Attack and Sp. Atk, so that a share more shows


def add(kind: str, base: int, rows: dict, seeds: int = 2, turns: int = 2, both: dict = STRONG_BOTH, state: str = WILD, **more) -> None:
	"""name: (the holder, the item, the player's move, the foe's, edits)"""
	CASES.update({f"{kind}-{name}-{k}": Case(state, seed(base, i, k), None, turns, {
		**LONG, **both, **foe(theirs), **player_move(mine), (who, HELD_ITEM): u16(item), **edits}, **more)
		for i, (name, (who, item, mine, theirs, edits)) in enumerate(rows.items()) for k in range(seeds)})


def is_a(species: int, who: int = 0) -> dict:
	return {(who, SPECIES): u16(species)}


# The items that act for a species: each with what it strengthens, with what it does not, and in another's hands.
PIKACHU, FARFETCHD, CUBONE, MAROWAK, CHANSEY, DITTO, CLAMPERL = 25, 83, 104, 105, 113, 132, 366
LATIAS, LATIOS, DIALGA, PALKIA, GIRATINA = 380, 381, 483, 484, 487
DRAGON_BREATH, METAL_CLAW, SHADOW_BALL = 225, 232, 247
rows = {}
for name, item, kinds, moves in (
	("light", 236, (PIKACHU,), (TACKLE, SWIFT)), ("club", 258, (CUBONE, MAROWAK), (TACKLE, SWIFT)), ("tooth", 226, (CLAMPERL,), (TACKLE, SWIFT)),
	("dew", 225, (LATIAS, LATIOS), (TACKLE, SWIFT)), ("adamant", 135, (DIALGA,), (METAL_CLAW, DRAGON_BREATH, TACKLE)),
	("lustrous", 136, (PALKIA,), (WATER_GUN, DRAGON_BREATH, TACKLE)), ("griseous", 112, (GIRATINA,), (SHADOW_BALL, DRAGON_BREATH, TACKLE))):
	rows.update({f"{name}-{kind}-{move}": (0, item, move, SPLASH, {**is_a(kind), (1, TYPES): bytes([WATER if move == SHADOW_BALL else NORMAL] * 2)})
	             for kind in kinds for move in moves})
	rows[f"{name}-other"] = (0, item, moves[-1 if len(moves) == 2 else 0], SPLASH, {**is_a(DITTO), (1, TYPES): bytes([WATER] * 2)})
add("species-hit", 0x75000000, rows, seeds=2)
add("species-struck", 0x75100000, {
	**{f"{name}-{kind}-{move}": (0, item, SPLASH, move, is_a(kind)) for name, item, kinds in (
		("scale", 227, (CLAMPERL,)), ("dew", 225, (LATIAS, LATIOS)), ("powder", 257, (DITTO,))) for kind in kinds for move in (TACKLE, SWIFT)},
	"scale-other": (0, 227, SPLASH, SWIFT, is_a(DITTO)), "powder-other": (0, 257, SPLASH, TACKLE, is_a(PIKACHU))})
add("species-sharp", 0x75200000, {
	"punch": (0, 256, TACKLE, SPLASH, is_a(CHANSEY)), "stick": (0, 259, TACKLE, SPLASH, is_a(FARFETCHD)),
	"punch-other": (0, 256, TACKLE, SPLASH, is_a(FARFETCHD)), "stick-other": (0, 259, TACKLE, SPLASH, is_a(CHANSEY))}, seeds=6, turns=5, both={})
QUICK = {(0, SPEED): u16(10)}
add("species-quick", 0x75300000, {
	"ditto": (0, 274, TACKLE, TACKLE, {**is_a(DITTO), **QUICK, (1, SPEED): u16(15)}), "tie": (0, 274, TACKLE, TACKLE, {**is_a(DITTO), **QUICK, (1, SPEED): u16(20)}),
	"other": (0, 274, TACKLE, TACKLE, {**is_a(CHANSEY), **QUICK, (1, SPEED): u16(15)})}, turns=3, both={})
# What lasts longer: the screens, the weather, a binding move; and what heals more.
REFLECT, LIGHT_SCREEN, SANDSTORM, RAIN_DANCE, SUNNY_DAY, HAIL, WRAP = 115, 113, 201, 240, 241, 258, 35
add("lasts-screen", 0x75400000, {
	"reflect": (0, 269, REFLECT, TACKLE, {}), "light": (0, 269, LIGHT_SCREEN, WATER_GUN, {}), "none": (0, 0, REFLECT, TACKLE, {}),
	"foe": (1, 269, TACKLE, REFLECT, {})}, turns=9, both={})
add("lasts-weather", 0x75500000, {
	"rain": (0, 285, RAIN_DANCE, WATER_GUN, {}), "sun": (0, 284, SUNNY_DAY, WATER_GUN, {}), "sand": (0, 283, SANDSTORM, TACKLE, {}),
	"hail": (0, 282, HAIL, TACKLE, {}), "other": (0, 284, RAIN_DANCE, WATER_GUN, {}), "foe": (1, 285, WATER_GUN, RAIN_DANCE, {})}, turns=9, both={})
add("lasts-bind", 0x75600000, {
	"wrap": (0, 286, WRAP, SPLASH, {}), "foe": (1, 286, SPLASH, WRAP, {}), "none": (0, 0, WRAP, SPLASH, {})}, seeds=4, turns=7, both={})
ABSORB, LEECH_SEED, INGRAIN, LEECH_LIFE = 71, 73, 275, 141
LOW_BOTH = {(b, HP): u16(HALF) for b in (0, 1)}
add("heals-root", 0x75700000, {
	"absorb": (0, 296, ABSORB, SPLASH, LOW_BOTH), "seed": (0, 296, LEECH_SEED, SPLASH, LOW_BOTH), "ingrain": (0, 296, INGRAIN, SPLASH, LOW_BOTH),
	"life": (0, 296, LEECH_LIFE, SPLASH, LOW_BOTH), "ooze": (0, 296, ABSORB, SPLASH, {**LOW_BOTH, (1, ABILITY): bytes([64])}),
	"seed-foe": (1, 296, LEECH_SEED, SPLASH, LOW_BOTH), "klutz": (0, 296, ABSORB, SPLASH, {**LOW_BOTH, (0, ABILITY): bytes([KLUTZ])})}, turns=3)
# A two-turn move at once, and a move used again and again.
SOLAR_BEAM, DIG, FLY, DIVE, BOUNCE, SHADOW_FORCE, FURY_ATTACK = 76, 91, 19, 291, 340, 467, 31
add("charge-herb", 0x75800000, {
	**{str(move): (0, 271, move, TACKLE, {(1, TYPES): bytes([WATER] * 2)}) for move in (SOLAR_BEAM, DIG, FLY, DIVE, BOUNCE, SHADOW_FORCE)},
	"foe": (1, 271, TACKLE, SOLAR_BEAM, {}), "klutz": (0, 271, DIG, TACKLE, {(0, ABILITY): bytes([KLUTZ])}), "sun": (0, 271, SOLAR_BEAM, SUNNY_DAY, {(0, SPEED): u16(5)})}, turns=3)
TWO = {(1, 0x0C): u16(TACKLE) + u16(WATER_GUN), (1, 0x2C): bytes([35, 25])}
add("again-metronome", 0x75900000, {
	"tackle": (0, 277, TACKLE, SPLASH, {}), "strikes": (0, 277, FURY_ATTACK, SPLASH, {}), "miss": (0, 277, ROCK_SLIDE, SPLASH, {}),
	"foe-two": (1, 277, SPLASH, TACKLE, TWO)}, seeds=3, turns=8, both={(0, 0x02): u16(30), (1, 0x02): u16(30)})
# The order of a turn.
EVEN = {(0, SPEED): u16(50), (1, SPEED): u16(50)}
add("order-tail", 0x75A00000, {
	"tail": (0, 279, TACKLE, TACKLE, {}), "incense": (0, 316, TACKLE, TACKLE, {}), "foe": (1, 279, TACKLE, TACKLE, {(0, SPEED): u16(5)}),
	"both": (0, 279, TACKLE, TACKLE, {(1, HELD_ITEM): u16(279)}), "both-slow": (0, 279, TACKLE, TACKLE, {(0, SPEED): u16(5), (1, HELD_ITEM): u16(279)}),
	"both-even": (0, 279, TACKLE, TACKLE, {**EVEN, (1, HELD_ITEM): u16(279)}), "stall": (0, 279, TACKLE, TACKLE, {(1, ABILITY): bytes([STALL])}),
	"stall-slow": (0, 279, TACKLE, TACKLE, {(0, SPEED): u16(5), (1, ABILITY): bytes([STALL])}), "first": (0, 279, 98, TACKLE, {}),
	"claw": (0, 279, TACKLE, TACKLE, {(1, HELD_ITEM): u16(217)})}, turns=4)
LOW, SLOW_LOW = {(0, HP): u16(50)}, {(0, HP): u16(50), (0, SPEED): u16(5)}
add("order-custap", 0x75B00000, {
	"low": (0, 210, TACKLE, SPLASH, SLOW_LOW), "struck": (0, 210, TACKLE, TACKLE, SLOW_LOW), "above": (0, 210, TACKLE, SPLASH, {(0, HP): u16(60), (0, SPEED): u16(5)}),
	"gluttony": (0, 210, TACKLE, SPLASH, {(0, HP): u16(90), (0, SPEED): u16(5), (0, ABILITY): bytes([GLUTTONY])}), "fast": (0, 210, TACKLE, SPLASH, LOW),
	"claw": (0, 210, TACKLE, TACKLE, {**SLOW_LOW, (1, HELD_ITEM): u16(217)}), "foe": (1, 210, TACKLE, TACKLE, {(1, HP): u16(50)}),
	"first": (0, 210, TACKLE, 98, SLOW_LOW), "klutz": (0, 210, TACKLE, SPLASH, {**SLOW_LOW, (0, ABILITY): bytes([KLUTZ])})}, turns=3, both={})
# The berries eaten at a hit, and the one for the next move's accuracy.
add("struck-berry", 0x75C00000, {
	"enigma": (0, 208, SPLASH, WATER_GUN, {(0, TYPES): bytes([FIRE] * 2)}), "enigma-plain": (0, 208, SPLASH, WATER_GUN, {}),
	"enigma-falls": (0, 208, SPLASH, WATER_GUN, {(0, TYPES): bytes([FIRE] * 2), (0, HP): u16(20)}), "jaboca": (0, 211, SPLASH, TACKLE, {}),
	"jaboca-special": (0, 211, SPLASH, WATER_GUN, {}), "rowap": (0, 212, SPLASH, WATER_GUN, {}), "rowap-physical": (0, 212, SPLASH, TACKLE, {}),
	"jaboca-guard": (0, 211, SPLASH, TACKLE, {(1, ABILITY): bytes([MAGIC_GUARD])}), "jaboca-strikes": (0, 211, SPLASH, FURY_ATTACK, {}),
	"jaboca-falls": (0, 211, SPLASH, TACKLE, {(1, HP): u16(20)}), "jaboca-last": (0, 211, SPLASH, TACKLE, {(0, HP): u16(5)}),
	"jaboca-klutz": (0, 211, SPLASH, TACKLE, {(0, ABILITY): bytes([KLUTZ])}), "foe": (1, 211, TACKLE, SPLASH, {})}, turns=2)
add("aim-micle", 0x75D00000, {
	"low": (0, 209, ROCK_SLIDE, SPLASH, LOW), "sleep": (0, 209, 95, SPLASH, LOW), "above": (0, 209, ROCK_SLIDE, SPLASH, {(0, HP): u16(60)}),
	"sure": (0, 209, TACKLE, SPLASH, LOW)}, seeds=6, turns=3, both={})
# Infatuation.
ATTRACT = 213
add("love", 0x75E00000, {
	"herb": (1, 219, ATTRACT, TACKLE, {}), "knot": (1, 280, ATTRACT, TACKLE, {}), "knot-own": (0, 280, ATTRACT, TACKLE, {}), "herb-own": (0, 219, TACKLE, ATTRACT, {}),
	"knot-struck": (0, 280, TACKLE, ATTRACT, {}), "knot-oblivious": (1, 280, ATTRACT, TACKLE, {(0, ABILITY): bytes([12])}),
	"knot-both": (0, 280, ATTRACT, TACKLE, {(1, HELD_ITEM): u16(280)})}, turns=3, both={**MALE, **FEMALE_FOE})
# Getting away: a run from a faster one, and from one that traps; a switch from one that traps.
TRAPPED = {(0, CONDITION): u32(0x04000000)}
CASES.update({f"away-run-{name}-{k}": Case(WILD, seed(0x75F00000, i, k), None, 1, {
	**LONG, **foe(TACKLE), (0, SPEED): u16(5), (1, SPEED): u16(100), (0, HELD_ITEM): u16(item), **edits}, run=True)
	for i, (name, (item, edits)) in enumerate({"ball": (228, {}), "none": (0, {}), "trapped": (228, TRAPPED), "shell": (295, TRAPPED),
	                                           "klutz": (228, {(0, ABILITY): bytes([KLUTZ])})}.items()) for k in range(3)})
CASES.update({f"away-shell-{k}": Case(WILD, seed(0x75F80000, k), None, 2, {
	**LONG, **foe(TACKLE), (0, HELD_ITEM): u16(295), **TRAPPED},
	switch="turn1", player_hp=(400, 400), mine=((74, (SPLASH,), 69),)) for k in range(2)})
# Follow-ups: a two-turn move at equal speeds, by the player's alone; Stall beside none and beside another; a Custap Berry held by one that is first
# already, whose foe is faster after its Agility; a Micle Berry before a move of another sort; a berry against a hit that fells; what Gluttony changes.
AGILITY = 97
add("charge-even", 0x76000000, {str(move): (0, 0, move, SPLASH, EVEN) for move in (DIG, FLY, SOLAR_BEAM)}, turns=4, both={})
add("charge-even-struck", 0x76100000, {str(move): (0, 0, move, TACKLE, EVEN) for move in (DIG, FLY)}, turns=4, both={})
add("order-still", 0x76200000, {
	"own": (0, 0, TACKLE, TACKLE, {(0, ABILITY): bytes([STALL])}), "foe": (1, 0, TACKLE, TACKLE, {(0, SPEED): u16(5), (1, ABILITY): bytes([STALL])}),
	"both": (0, 0, TACKLE, TACKLE, {(0, ABILITY): bytes([STALL]), (1, ABILITY): bytes([STALL])}),
	"tail": (0, 279, TACKLE, TACKLE, {(0, ABILITY): bytes([STALL])})}, turns=3)
add("order-custap-kept", 0x76300000, {"fast": (0, 210, TACKLE, AGILITY, {**LOW, (0, SPEED): u16(10)})}, turns=4, both={})
add("aim-micle-status", 0x76400000, {"splash": (0, 209, SPLASH, TACKLE, LOW), "foe": (1, 209, TACKLE, ROCK_SLIDE, {(1, HP): u16(50)})}, seeds=4, turns=3, both={})
add("pinch-gluttony", 0x76500000, {
	"liechi": (0, 201, SPLASH, SPLASH, {(0, HP): u16(90), (0, ABILITY): bytes([GLUTTONY])}), "taste": (0, 159, SPLASH, SPLASH, {(0, HP): u16(90), (0, ABILITY): bytes([GLUTTONY])}),
	"sitrus": (0, 158, SPLASH, SPLASH, {(0, HP): u16(110), (0, ABILITY): bytes([GLUTTONY])}), "above": (0, 201, SPLASH, SPLASH, {(0, HP): u16(110), (0, ABILITY): bytes([GLUTTONY])})}, turns=2)
# Two moves that miss often, and one that is no hit between two that are.
add("count-metronome", 0x76600000, {
	"miss": (1, 277, SPLASH, FURY_ATTACK, {(1, 0x0E): u16(ROCK_SLIDE), (1, 0x2D): bytes([10])}), "splash": (1, 277, SPLASH, TACKLE, {(1, 0x0E): u16(SPLASH), (1, 0x2D): bytes([10])}),
	"growl": (1, 277, SPLASH, TACKLE, {(1, 0x0E): u16(45), (1, 0x2D): bytes([10])})}, seeds=4, turns=8, both={(0, 0x02): u16(30), (1, 0x02): u16(30)})
# What takes a Micle Berry's mark: a status move at the other, and a move that reaches nobody.
add("aim-mark", 0x76700000, {"growl": (0, 209, 45, SPLASH, LOW), "hidden": (0, 209, TACKLE, DIG, LOW)}, seeds=2, turns=3, both={})
# A wild one that falls gives its experience late: the record waits for the battle's end.
CASES = {name: case if case.run or case.switch else case._replace(closing=True) for name, case in CASES.items()}
