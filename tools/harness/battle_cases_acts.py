"""battle_turns.py's cases of a trainer that switches out or uses an item on a turn in which the player switches or uses an
item, and of its switch-out test after the player's switch (battle.md, The trainer's switch-out test)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (Case, HP, LONG, PAIR, PAIR_HEALS, player_move, SPEED, TRAINER, TYPES, u16)  # noqa: E402

CASES: dict[str, Case] = {}

TACKLE, SCRATCH, BITE, EMBER, SPLASH = 33, 10, 44, 52, 150
RATTATA, TURTWIG, PIPLUP, STARLY = 19, 387, 393, 396
FLASH_FIRE = 18
POTION, X_ATTACK = 17, 57
GHOST = {(0, TYPES): bytes([7, 7])}
# A foe with two moves of the Normal type, neither of which does anything to a Ghost: test c.
BARRED = {**LONG, **GHOST, (1, 0x0C): u16(TACKLE) + u16(SCRATCH) + u16(0) * 2, (1, 0x2C): bytes([30, 30, 0, 0])}
ORDERS = {"slower": (50, 100), "faster": (100, 50), "tie": (80, 80)}   # the player's speed and the foe's


def seed(base: int, i: int, k: int) -> int:
	return (base + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF


def speeds(order: str) -> dict:
	return {(0, SPEED): u16(ORDERS[order][0]), (1, SPEED): u16(ORDERS[order][1])}


# Test c by itself: what the reserves' moves do to the player's Ghost.
RESERVES = {
	"strong": ((RATTATA, (BITE,)),), "even": ((RATTATA, (EMBER,)),), "none": ((RATTATA, (TACKLE,)),),
	"even-strong": ((RATTATA, (EMBER, BITE)),), "both": ((RATTATA, (EMBER,)), (STARLY, (BITE,))),
	"strongs": ((RATTATA, (BITE, BITE)), (STARLY, (BITE,))), "evens": ((RATTATA, (EMBER, EMBER)), (STARLY, (EMBER,))),
	"status": ((RATTATA, (SPLASH,)),),
}
CASES.update({f"acts-c-{name}-{k}": Case(
	TRAINER, seed(0xD0000000, i, k), None, 3, {**BARRED, **player_move(SPLASH), **speeds("slower")}, switch="enemy", flags=1,
	player_hp=(200, 200), reserves=reserves) for i, (name, reserves) in enumerate(RESERVES.items()) for k in range(6)})
# Both switch, or the player's item is used as the trainer switches.
CASES.update({f"acts-both-{order}-{k}": Case(
	PAIR, seed(0xD1000000, i, k), None, 3, {**BARRED, **speeds(order)}, switch="turn1", flags=1, player_hp=(200, 200),
	mine=((TURTWIG, (TACKLE,)),), reserves=((RATTATA, (BITE,)),), unasked=True) for i, order in enumerate(ORDERS) for k in range(6)})
CASES.update({f"acts-healout-{order}-{k}": Case(
	PAIR_HEALS, seed(0xD2000000, i, k), None, 3, {**BARRED, (0, HP): u16(100), **speeds(order)}, heal=POTION, flags=1, player_hp=(100, 200),
	reserves=((RATTATA, (BITE,)),), unasked=True) for i, order in enumerate(ORDERS) for k in range(4)})
# The trainer uses an item as the player switches or uses one.
CASES.update({f"acts-item-{name}-{order}-{k}": Case(
	PAIR, seed(0xD3000000, 8 * j + i, k), None, 3, {**LONG, (1, HP): u16(hp), **speeds(order)}, switch="turn1", flags=1,
	player_hp=(200, 200), mine=((TURTWIG, (TACKLE,)),), items=(item,), unasked=True)
	for j, (name, item, hp) in enumerate((("x", X_ATTACK, 200), ("potion", POTION, 40))) for i, order in enumerate(ORDERS)
	for k in range(2)})
CASES.update({f"acts-items-{name}-{order}-{k}": Case(
	PAIR_HEALS, seed(0xD4000000, 8 * j + i, k), None, 3, {**LONG, (0, HP): u16(100), (1, HP): u16(hp), **speeds(order)}, heal=POTION, flags=1,
	player_hp=(100, 200), items=(item,), unasked=True)
	for j, (name, item, hp) in enumerate((("x", X_ATTACK, 200), ("potion", POTION, 40))) for i, order in enumerate(ORDERS)
	for k in range(2)})
# The test after the player's switch: a reserve that would hit the newcomer hard, one that would absorb, and none.
AFTER = {"hitter": ((STARLY, (EMBER,)),), "absorber": ((RATTATA, (EMBER,), FLASH_FIRE),), "none": ((RATTATA, (TACKLE,)),)}
CASES.update({f"acts-after-{name}-{order}-{k}": Case(
	PAIR, seed(0xD5000000, 8 * j + i, k), None, 4,
	{**LONG, (1, 0x0C): u16(TACKLE) + u16(EMBER) + u16(0) * 2, (1, 0x2C): bytes([30, 30, 0, 0]), **speeds(order)}, switch="turn1",
	flags=1, player_hp=(200, 200), mine=((TURTWIG, (EMBER,)),), reserves=reserves)
	for j, (name, reserves) in enumerate(AFTER.items()) for i, order in enumerate(ORDERS) for k in range(3)})
