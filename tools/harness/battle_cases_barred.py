"""battle_turns.py's cases of what an ability does to a hit after its damage: to its critical hit, and to the HP it drains
(battle.md, Liquid Ooze; Critical hits and abilities)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, Case, CONDITION, HP, LONG, MAX_HP, MOLD_BREAKER, player_move, u16, u32, WILD  # noqa: E402
from battle_cases_immune import foe, seed  # noqa: E402

CASES: dict[str, Case] = {}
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
