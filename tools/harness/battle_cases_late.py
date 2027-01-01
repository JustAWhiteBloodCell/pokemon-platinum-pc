"""battle_turns.py's cases of moves first met after the League: Facade, Superpower, Teeter Dance and Heal Block (battle-moves-2.md)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, Case, CONDITION, HP, LONG, player_move, SPEED, STATUS, TRAINER, TYPES, u16, u32, WILD  # noqa: E402
from battle_cases_immune import foe, seed  # noqa: E402

CASES: dict[str, Case] = {}
FACADE, SUPERPOWER, TEETER, TACKLE, SPLASH, SAFEGUARD, SUBSTITUTE, HEAL_BLOCK = 263, 276, 298, 33, 150, 219, 164, 377
OWN_TEMPO, GUTS, GHOST, FLYING = 20, 62, 7, 2
ATTACK_STAGE, DEFENCE_STAGE = 0x18 + 1, 0x18 + 2   # 6 when unchanged
ILL = {"well": 0, "asleep": 4, "poison": 0x08, "burn": 0x10, "paralysed": 0x40, "toxic": 0x80}


def theirs(move: int, pp: int = 20) -> dict:
	"""The trainer's `move` beside Tackle."""
	return {(1, 0x0C): u16(move) + u16(TACKLE), (1, 0x2C): bytes([pp, 35])}


# Facade by the player with each status, and with a burn and Guts; then the trainer's beside Tackle at a player with each.
CASES.update({f"facade-{name}-{k}": Case(WILD, seed(0x60000000, i, k), None, 3, {**LONG, **player_move(FACADE), **foe(SPLASH), (0, STATUS): u32(status)})
              for i, (name, status) in enumerate(ILL.items()) if name != "asleep" for k in range(3)})
CASES.update({f"facade-guts-{k}": Case(WILD, seed(0x60100000, 0, k), None, 3, {
	**LONG, **player_move(FACADE), **foe(SPLASH), (0, STATUS): u32(ILL["burn"]), (0, ABILITY): bytes([GUTS])}) for k in range(3)})
CASES.update({f"facade-ai-{name}-{flags}-{k}": Case(TRAINER, seed(0x60200000, i, k, flags), None, 3, {
	**LONG, **player_move(SPLASH), **theirs(FACADE), (0, STATUS): u32(status)}, flags=flags)
	for i, (name, status) in enumerate(ILL.items()) for flags in (1, 7) for k in range(3)})
CASES.update({f"facade-ai-own-{k}": Case(TRAINER, seed(0x60300000, 0, k), None, 3, {
	**LONG, **player_move(SPLASH), **theirs(FACADE), (1, STATUS): u32(ILL["poison"])}, flags=7) for k in range(3)})

# Beside Splash, which ties with it, so that flag 2's +1 shows.
CASES.update({f"facadeidle-{name}-{k}": Case(TRAINER, seed(0x60400000, i, k), None, 4, {
	**LONG, **player_move(SPLASH), (1, 0x0C): u16(FACADE) + u16(SPLASH), (1, 0x2C): bytes([20, 35]), (0, STATUS): u32(status)}, flags=7)
	for i, (name, status) in enumerate(ILL.items()) for k in range(3)})

# Superpower by the player, from a floor of either stage too; the trainer's beside Tackle by its HP, the order, its attack and the type.
FLOOR = {"plain": {}, "attack": {(0, ATTACK_STAGE): bytes([0])}, "defence": {(0, DEFENCE_STAGE): bytes([0])}}
CASES.update({f"superpower-{name}-{k}": Case(WILD, seed(0x61000000, i, k), None, 3, {**LONG, **player_move(SUPERPOWER), **foe(SPLASH), **edits})
              for i, (name, edits) in enumerate(FLOOR.items()) for k in range(3)})
CASES.update({f"superpower-ai-{hp}-{speed}-{k}": Case(TRAINER, seed(0x61100000, i, k, speed), None, 3, {
	**LONG, **player_move(SPLASH), **theirs(SUPERPOWER, 5), (1, HP): u16(hp), (0, SPEED): u16(100), (1, SPEED): u16(speed)}, flags=7)
	for i, hp in enumerate((200, 120, 118, 82, 80)) for speed in (5, 100, 300) for k in range(2)})
OTHERS = {"lowered": {(1, ATTACK_STAGE): bytes([5])}, "raised": {(1, ATTACK_STAGE): bytes([7])}, "ghost": {(0, TYPES): bytes([GHOST, GHOST])},
          "flying": {(0, TYPES): bytes([FLYING, FLYING])}}
CASES.update({f"superpower-ai-{name}-{flags}-{k}": Case(TRAINER, seed(0x61200000, i, k, flags), None, 3, {
	**LONG, **player_move(SPLASH), **theirs(SUPERPOWER, 5), (1, HP): u16(60), (0, SPEED): u16(100), (1, SPEED): u16(5), **edits}, flags=flags)
	for i, (name, edits) in enumerate(OTHERS.items()) for flags in (1, 7) for k in range(2)})

# The AI rates no damage for Superpower, so beside Tackle it never takes it: beside Splash its flag 2 terms show.
IDLE = {(1, 0x0C): u16(SUPERPOWER) + u16(SPLASH), (1, 0x2C): bytes([10, 35])}
CASES.update({f"superidle-{hp}-{speed}-{k}": Case(TRAINER, seed(0x61300000, i, k, speed), None, 4, {
	**LONG, **player_move(SPLASH), **IDLE, (1, HP): u16(hp), (0, SPEED): u16(100), (1, SPEED): u16(speed)}, flags=7)
	for i, hp in enumerate((200, 120, 118, 82, 80)) for speed in (5, 100, 300) for k in range(2)})
CASES.update({f"superidle-{name}-{k}": Case(TRAINER, seed(0x61400000, i, k), None, 4, {
	**LONG, **player_move(SPLASH), **IDLE, (1, HP): u16(60), (0, SPEED): u16(100), (1, SPEED): u16(5), **edits}, flags=7)
	for i, (name, edits) in enumerate(OTHERS.items()) for k in range(2)})

# Teeter Dance by the player at a plain foe, at Own Tempo, at one confused already and behind Safeguard and a substitute; the trainer's beside Tackle.
DANCED = {"plain": foe(), "tempo": foe(ability=OWN_TEMPO), "confused": {**foe(), (1, CONDITION): u32(3)}, "guarded": foe(SAFEGUARD),
          "decoy": foe(SUBSTITUTE)}
CASES.update({f"teeter-{name}-{k}": Case(WILD, seed(0x62000000, i, k), None, 4, {**LONG, **player_move(TEETER), **edits,
                                                                                **({(0, SPEED): u16(5)} if name in ("guarded", "decoy") else {})})
              for i, (name, edits) in enumerate(DANCED.items()) for k in range(3)})
AT = {"plain": {}, "confused": {(0, CONDITION): u32(4)}, "tempo": {(0, ABILITY): bytes([OWN_TEMPO])}, "low": {(0, HP): u16(50)}}
CASES.update({f"teeter-ai-{name}-{flags}-{k}": Case(TRAINER, seed(0x62100000, i, k, flags), None, 4, {
	**LONG, **player_move(SPLASH), **theirs(TEETER), **edits}, flags=flags)
	for i, (name, edits) in enumerate(AT.items()) for flags in (1, 7) for k in range(3)})

# Heal Block by the player, then Splash, at a wild one that heals or drains beside Tackle or alone, until the block is over and it is used
# again: (its moves, edits). The mark and the count are in the battler's words.
RECOVER, INGRAIN, AQUA_RING, ABSORB, LEECH_SEED = 105, 275, 392, 71, 73
HURT = {(1, HP): u16(60)}
BLOCKED = {"recover": ((RECOVER, TACKLE), HURT), "drain": ((ABSORB,), HURT), "roots": ((INGRAIN,), HURT), "ring": ((AQUA_RING,), HURT),
           "seed": ((LEECH_SEED,), HURT), "decoy": ((SUBSTITUTE,), {(1, SPEED): u16(300)}), "plain": ((SPLASH,), {})}


def four(who: int, moves: tuple[int, ...], pp: int = 20) -> dict:
	ids = (*moves, 0, 0, 0, 0)[:4]
	return {(who, 0x0C): b"".join(u16(m) for m in ids), (who, 0x2C): bytes([pp if m else 0 for m in ids])}


CASES.update({f"healblock-{name}-{k}": Case(WILD, seed(0x63000000, i, k), None, 8, {
	**LONG, **foe(), **four(0, (HEAL_BLOCK,)), **four(1, moves), **edits, (0, SPEED): u16(200)})
	for i, (name, (moves, edits)) in enumerate(BLOCKED.items()) for k in range(2)})
# The trainer's beside Tackle: at a plain player, one that has used Recover, one with Aqua Ring and one blocked already.
CASES.update({f"healblock-ai-{name}-{flags}-{k}": Case(TRAINER, seed(0x63100000, i, k, flags), None, 6, {
	**LONG, **theirs(HEAL_BLOCK), **four(0, (move,)), (0, HP): u16(90)}, flags=flags)
	for i, (name, move) in enumerate({"plain": SPLASH, "recover": RECOVER, "ring": AQUA_RING}.items()) for flags in (1, 7) for k in range(4)})
# A blocked one's Leech Seed on a player that is no Grass type: it saps and feeds nothing.
CASES.update({f"blockseed-{k}": Case(WILD, seed(0x63200000, 0, k), None, 7, {
	**LONG, **foe(), **four(0, (HEAL_BLOCK,)), **four(1, (LEECH_SEED,)), **HURT, (0, SPEED): u16(200), (0, TYPES): bytes([0, 0])}) for k in range(4)})
