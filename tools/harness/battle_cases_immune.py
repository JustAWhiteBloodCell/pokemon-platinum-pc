"""battle_turns.py's cases of the player's moves at a wild Pokémon they do nothing to, by its type or its ability, and of the
abilities that change a hit by what came before it (battle.md, Abilities)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, BURNED, Case, FEMALE_FOE, LONG, MALE, MOLD_BREAKER, NO_GUARD, player_move, SOLARBEAM, SPEED, STATUS, TYPES, u16, WILD  # noqa: E402

CASES: dict[str, Case] = {}

TACKLE, EMBER = 33, 52
NORMAL, POISON, GROUND, STEEL, FIRE, ELECTRIC, GRASS = 0, 3, 4, 8, 10, 13, 12


def seed(base: int, *at: int) -> int:
	return (base + sum(n * step for n, step in zip(at, (0x51F2B3, 0x3D4C5B7, 0x1357)))) & 0xFFFFFFFF


def foe(move: int = TACKLE, ability: int | None = None, types: int = NORMAL) -> dict:
	"""The wild one with `move` alone, and no ability but the one given."""
	return {(0, SPEED): u16(200), (1, 0x0C): u16(move) + u16(0) * 3, (1, 0x2C): bytes([35, 0, 0, 0]),
	        (1, ABILITY): bytes([ability or 0]), (1, TYPES): bytes([types, types])}


# A status move at who it cannot touch: (move, its name, who by its name: the type and the ability).
POISONED = {"poison": (POISON, None), "steel": (STEEL, None), "immunity": (NORMAL, 17)}
SLEEPLESS = {"insomnia": (NORMAL, 15), "vital": (NORMAL, 72)}
UNTOUCHED = {
	"poisonpowder": (77, POISONED), "toxic": (92, POISONED),
	"wisp": (261, {"fire": (FIRE, None), "veil": (NORMAL, 41), "flash": (NORMAL, 18)}),
	"wave": (86, {"ground": (GROUND, None), "electric": (ELECTRIC, None), "limber": (NORMAL, 7), "motor": (NORMAL, 78), "volt": (NORMAL, 10)}),
	"spore": (78, {"limber": (NORMAL, 7), "grass": (GRASS, None)}),
	"powder": (79, SLEEPLESS), "yawn": (281, SLEEPLESS),
	"ray": (109, {"tempo": (NORMAL, 20)}), "swagger": (207, {"tempo": (NORMAL, 20)}),
}
CASES.update({f"untouched-{name}-{who}-{k}": Case(
	WILD, seed(0xD8000000, i * 8 + j, k), None, 3, {**LONG, **player_move(move), **foe(ability=ability, types=types)})
	for i, (name, (move, at)) in enumerate(UNTOUCHED.items()) for j, (who, (types, ability)) in enumerate(at.items()) for k in range(3)})
CASES.update({f"untouched-{name}-oblivious-{k}": Case(
	WILD, seed(0xD8800000, i, k), None, 3, {**LONG, **player_move(move), **foe(ability=12), **MALE, **FEMALE_FOE})
	for i, (name, move) in enumerate({"attract": 213, "captivate": 445}.items()) for k in range(3)})
# An ability read past by Mold Breaker, and Own Tempo at a move that confuses by its chance (DynamicPunch).
BREAKER = {"toxic": (92, 17), "wisp": (261, 41), "wisp-flash": (261, 18), "wave": (86, 7), "powder": (79, 15), "ray": (109, 20), "swagger": (207, 20),
           "yawn": (281, 72), "drill": (32, 5)}
CASES.update({f"breaker-{name}-{k}": Case(
	WILD, seed(0xDB800000, i, k), None, 3, {**LONG, **player_move(move), **foe(ability=theirs), (0, ABILITY): bytes([MOLD_BREAKER])}, closing=name == "drill")
	for i, (name, (move, theirs)) in enumerate(BREAKER.items()) for k in range(2)})
CASES.update({f"breaker-{name}-oblivious-{k}": Case(
	WILD, seed(0xDB900000, i, k), None, 3, {**LONG, **player_move(move), **foe(ability=12), **MALE, **FEMALE_FOE, (0, ABILITY): bytes([MOLD_BREAKER])})
	for i, (name, move) in enumerate({"attract": 213, "captivate": 445}.items()) for k in range(2)})
CASES.update({f"untouched-punch-tempo-{k}": Case(
	WILD, seed(0xDBA00000, 0, k), None, 3, {**LONG, **player_move(223), **foe(ability=20), (1, 0x08): u16(200)}) for k in range(4)})
# A one-hit knock-out at Sturdy, and with No Guard on either; Fake Out again after its user's first turn.
CASES.update({f"untouched-drill-{name}-{k}": Case(
	WILD, seed(0xD9000000, i, k), None, 3, {**LONG, **player_move(32), **foe(ability=theirs), **({(0, ABILITY): bytes([ours])} if ours else {})}, closing=True)
	for i, (name, (ours, theirs)) in enumerate({"sturdy": (None, 5), "ours": (NO_GUARD, None), "theirs": (None, NO_GUARD)}.items())
	for k in range(3)})
CASES.update({f"untouched-fakeout-{k}": Case(WILD, seed(0xD9800000, 0, k), None, 3, {**LONG, **player_move(252), **foe()}) for k in range(3)})
# SolarBeam in the weathers that weaken it, which the faster wild one begins as the first beam gathers.
CASES.update({f"weak-beam-{name}-{k}": Case(
	WILD, seed(0xDA000000, i, k), None, 4, {**LONG, **player_move(SOLARBEAM), **foe(weather), (0, SPEED): u16(20)})
	for i, (name, weather) in enumerate({"rain": 240, "sand": 201, "hail": 258}.items()) for k in range(3)})
# Guts with each status: the player's Tackle.
GUTS = 62
CASES.update({f"guts-{name}-{k}": Case(
	WILD, seed(0xDA800000, i, k), None, 3, {**LONG, **player_move(TACKLE), **foe(), (0, ABILITY): bytes([GUTS]), (0, STATUS): u16(status)})
	for i, (name, status) in enumerate({"burn": BURNED, "poison": 0x08, "toxic": 0x80, "paralysis": 0x40}.items()) for k in range(3)})
# Flash Fire lit by a Fire move: the holder's own Fire moves from then on, and another of its moves.
FLASH_FIRE, WISP = 18, 261
HOT = {(1, 0x08): u16(60)}   # a Special Attack that shows half as much again
LIT = {
	"foe": {**player_move(EMBER), **foe(EMBER, FLASH_FIRE), **HOT},
	"foe-tackle": {**player_move(EMBER), **foe(TACKLE, FLASH_FIRE)},
	"foe-wisp": {**player_move(WISP), **foe(EMBER, FLASH_FIRE), **HOT},
	"mine": {**player_move(EMBER), **foe(EMBER), (0, SPEED): u16(1), (0, ABILITY): bytes([FLASH_FIRE])},
	"both": {**player_move(EMBER), **foe(EMBER, FLASH_FIRE), (0, ABILITY): bytes([FLASH_FIRE])},
}
CASES.update({f"lit-{name}-{k}": Case(WILD, seed(0xDB000000, i, k), None, 4, {**LONG, **edits})
	for i, (name, edits) in enumerate(LIT.items()) for k in range(3)})
