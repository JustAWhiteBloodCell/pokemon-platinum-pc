"""battle_turns.py's cases of what an ability does to a hit after its damage: to its critical hit, to the HP it drains, and to the
status its chance or Synchronize gives; and of Rapid Spin with hazards on its user's side (battle.md, Abilities)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, Case, CONDITION, HP, LONG, MAX_HP, MOLD_BREAKER, player_move, SPEED, TYPES, u16, u32, WILD  # noqa: E402
from battle_cases_immune import foe, seed  # noqa: E402

CASES: dict[str, Case] = {}
NORMAL, POISON, FIRE = 0, 3, 10
FOCUSED, SLASH, SPLASH = 0x00100000, 163, 150


def mine(ability: int) -> dict:
	return {(0, ABILITY): bytes([ability])}


# Critical hits: Slash under Focus Energy, 1 in 3; Super Luck one stage more; Battle Armor and Shell Armor, and read past.
SUPER_LUCK, SNIPER, BATTLE_ARMOR, SHELL_ARMOR = 105, 97, 4, 75
KEEN = {(0, CONDITION): u32(FOCUSED)}
CRITICAL = {
	"plain": {**KEEN, **foe()}, "sniper": {**KEEN, **foe(), **mine(SNIPER)}, "luck": {**foe(), **mine(SUPER_LUCK)},
	"luck-focus": {**KEEN, **foe(), **mine(SUPER_LUCK)}, "battle": {**KEEN, **foe(ability=BATTLE_ARMOR)},
	"shell": {**KEEN, **foe(ability=SHELL_ARMOR)}, "breaker": {**KEEN, **foe(ability=BATTLE_ARMOR), **mine(MOLD_BREAKER)},
	"sniper-foe": {**foe(SLASH, SNIPER), (1, CONDITION): u32(FOCUSED)},
}
CASES.update({f"barred-critical-{name}-{k}": Case(WILD, seed(0x5A000000, i, k), None, 6, {**LONG, **player_move(SLASH), **edits, (1, HP): u16(900), (1, MAX_HP): u16(900)})
	for i, (name, edits) in enumerate(CRITICAL.items()) for k in range(3)})
# A drain at Liquid Ooze, and Leech Seed: the user hurt, knocked out by it, and with Magic Guard.
OOZE, MAGIC_GUARD, ABSORB, LEECH_SEED = 64, 98, 71, 73
OOZES = {
	"absorb": player_move(ABSORB), "absorb-guard": {**player_move(ABSORB), **mine(MAGIC_GUARD)},
	"absorb-breaker": {**player_move(ABSORB), **mine(MOLD_BREAKER)},
	"seed": player_move(LEECH_SEED), "seed-guard": {**player_move(LEECH_SEED), **mine(MAGIC_GUARD)},
}
CASES.update({f"barred-ooze-{name}-{k}": Case(WILD, seed(0x5A800000, i, k), None, 3, {**LONG, **edits, **foe(ability=OOZE)})
	for i, (name, edits) in enumerate(OOZES.items()) for k in range(3)})
CASES.update({f"barred-ooze-{name}-down-{k}": Case(WILD, seed(0x5AC00000, i, k), None, 2, {**LONG, **player_move(move), **foe(SPLASH, OOZE), (0, HP): u16(hp)}, closing=True)
	for i, (name, (move, hp)) in enumerate({"absorb": (ABSORB, 1), "seed": (LEECH_SEED, 20)}.items()) for k in range(2)})
# A status by its chance, Serene Grace's double: at an ability that keeps it off, in sun for Leaf Guard, and read past.
SERENE_GRACE, LEAF_GUARD, SUNNY_DAY = 32, 102, 241
CHANCES = {"limber": (34, 7), "veil": (221, 41), "immunity": (188, 17), "insomnia-none": (34, 15)}
CASES.update({f"barred-chance-{name}-{k}": Case(WILD, seed(0x5B000000, i, k), None, 4, {**LONG, **player_move(move), **foe(ability=theirs), **mine(SERENE_GRACE)})
	for i, (name, (move, theirs)) in enumerate(CHANCES.items()) for k in range(3)})
CASES.update({f"barred-chance-{name}-breaker-{k}": Case(WILD, seed(0x5B400000, i, k), None, 5, {**LONG, **player_move(move), **foe(ability=theirs), **mine(MOLD_BREAKER)})
	for i, (name, (move, theirs)) in enumerate(CHANCES.items()) if theirs != 15 for k in range(4)})
CASES.update({f"barred-sun-{name}-{k}": Case(WILD, seed(0x5B800000, i, k), None, 4, {**LONG, **player_move(move), **foe(SUNNY_DAY, LEAF_GUARD, types), **mine(SERENE_GRACE)})
	for i, (name, (move, types)) in enumerate({"body": (34, NORMAL), "wave": (86, NORMAL), "toxic": (92, NORMAL), "wisp": (261, NORMAL),
	                                          "powder": (79, NORMAL), "yawn": (281, NORMAL), "ice": (59, NORMAL)}.items()) for k in range(3)})
CASES.update({f"barred-ice-{k}": Case(WILD, seed(0x5BC00000, 0, k), None, 5, {**LONG, **player_move(59), **foe(SUNNY_DAY), **mine(SERENE_GRACE)}) for k in range(6)})
# Synchronize at a user its status cannot reach, by an ability or a type; and Poison Fang at it.
SYNCHRONIZE = 28
PASSED = {
	"wave-limber": (86, mine(7)), "body-limber": (34, mine(7)), "toxic-immunity": (92, mine(17)), "toxic-poison": (92, {(0, TYPES): bytes([POISON] * 2)}),
	"wisp-veil": (261, mine(41)), "wisp-fire": (261, {(0, TYPES): bytes([FIRE] * 2)}), "sacred-veil": (221, mine(41)),
	"sacred-fire": (221, {(0, TYPES): bytes([FIRE] * 2)}), "fang": (305, mine(SERENE_GRACE)), "fang-poison": (305, {(0, TYPES): bytes([POISON] * 2)}),
}
CASES.update({f"barred-sync-{name}-{k}": Case(WILD, seed(0x5C000000, i, k), None, 3, {**LONG, **player_move(move), **foe(ability=SYNCHRONIZE), **edits})
	for i, (name, (move, edits)) in enumerate(PASSED.items()) for k in range(4)})
# Rapid Spin with what the faster wild one laid on its user's side.
CASES.update({f"barred-spin-{name}-{k}": Case(WILD, seed(0x5C800000, i, k), None, 3, {**LONG, **player_move(229), **foe(move), (0, SPEED): u16(20)})
	for i, (name, move) in enumerate({"toxic": 390, "rocks": 446}.items()) for k in range(2)})
