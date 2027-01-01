"""battle_turns.py's cases of SolarBeam in the weathers that weaken it, and of Guts (battle-moves-3.md, SolarBeam; battle.md, Guts)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, BURNED, Case, LONG, player_move, SOLARBEAM, SPEED, STATUS, TYPES, u16, WILD  # noqa: E402

CASES: dict[str, Case] = {}

TACKLE, NORMAL = 33, 0


def seed(base: int, *at: int) -> int:
	return (base + sum(n * step for n, step in zip(at, (0x51F2B3, 0x3D4C5B7, 0x1357)))) & 0xFFFFFFFF


def foe(move: int = TACKLE, ability: int | None = None, types: int = NORMAL) -> dict:
	"""The wild one with `move` alone, and no ability but the one given."""
	return {(0, SPEED): u16(200), (1, 0x0C): u16(move) + u16(0) * 3, (1, 0x2C): bytes([35, 0, 0, 0]),
	        (1, ABILITY): bytes([ability or 0]), (1, TYPES): bytes([types, types])}


# SolarBeam in the weathers that weaken it, which the faster wild one begins as the first beam gathers.
CASES.update({f"weak-beam-{name}-{k}": Case(
	WILD, seed(0xDA000000, i, k), None, 4, {**LONG, **player_move(SOLARBEAM), **foe(weather), (0, SPEED): u16(20)})
	for i, (name, weather) in enumerate({"rain": 240, "sand": 201, "hail": 258}.items()) for k in range(3)})
# Guts with each status: the player's Tackle.
GUTS = 62
CASES.update({f"guts-{name}-{k}": Case(
	WILD, seed(0xDA800000, i, k), None, 3, {**LONG, **player_move(TACKLE), **foe(), (0, ABILITY): bytes([GUTS]), (0, STATUS): u16(status)})
	for i, (name, status) in enumerate({"burn": BURNED, "poison": 0x08, "toxic": 0x80, "paralysis": 0x40}.items()) for k in range(3)})
