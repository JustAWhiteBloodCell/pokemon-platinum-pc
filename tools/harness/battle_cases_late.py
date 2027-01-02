"""battle_turns.py's cases of moves first met after the League: Facade, Superpower, Teeter Dance, Heal Block and Trick
(battle-moves-2.md)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, Case, CONDITION, HELD_ITEM, HP, LONG, player_move, SPEED, STATUS, TRAINER, TYPES, u16, u32, WILD  # noqa: E402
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

# Trick by the player at a wild one that uses Splash: who holds what shows by the Sitrus Berry, which heals its holder at or under half HP
# at the turn's end, here the one it goes to; then Trick again brings back what is left. What bars it: (the player's item, the foe's, edits).
TRICK, SITRUS, POTION, MAIL, GRISEOUS, STICKY, MULTITYPE = 271, 158, 17, 137, 112, 60, 121
LOW_FOE, LOW_MINE = {(1, HP): u16(60)}, {(0, HP): u16(60)}
SWAPPED = {"give": (SITRUS, 0, LOW_FOE), "take": (0, SITRUS, LOW_MINE), "both": (SITRUS, POTION, LOW_FOE), "none": (0, 0, LOW_FOE),
           "mail-mine": (MAIL, SITRUS, LOW_MINE), "mail-theirs": (SITRUS, MAIL, LOW_FOE), "orb": (GRISEOUS, SITRUS, LOW_MINE),
           "sticky": (SITRUS, POTION, {**LOW_FOE, (1, ABILITY): bytes([STICKY])}), "sticky-mine": (SITRUS, 0, {**LOW_FOE, (0, ABILITY): bytes([STICKY])}),
           "sticky-empty": (SITRUS, 0, {**LOW_FOE, (1, ABILITY): bytes([STICKY])}),
           "multitype": (SITRUS, 0, {**LOW_FOE, (1, ABILITY): bytes([MULTITYPE])}),
           "decoy": (SITRUS, 0, {**LOW_FOE, **foe(SUBSTITUTE), (0, SPEED): u16(5)})}
CASES.update({f"trick-{name}-{k}": Case(WILD, seed(0x64000000, i, k), None, 3, {
	**LONG, **foe(SPLASH), **player_move(TRICK), (0, HELD_ITEM): u16(mine), (1, HELD_ITEM): u16(theirs), **edits})
	for i, (name, (mine, theirs, edits)) in enumerate(SWAPPED.items()) for k in range(2)})
# The trainer's, which never takes: beside Splash, which ties with it where nothing is taken off, or beside Tackle; its own item and the
# player's; its player of a species with one ability, or with two of which one is Sticky Hold (Shellos).
SHELLOS = 422
HELD = {"bare": (0, 0, {}), "mine": (0, POTION, {}), "both": (SITRUS, POTION, {}), "theirs": (SITRUS, 0, {}),
        "shellos": (0, POTION, {(0, 0): u16(SHELLOS)}), "low": (0, SITRUS, LOW_MINE)}
CASES.update({f"trick-ai-{name}-{beside}-{flags}-{k}": Case(TRAINER, seed(0x64100000, i, k, flags + beside), None, 4, {
	**LONG, **player_move(SPLASH), (1, 0x0C): u16(TRICK) + u16(beside), (1, 0x2C): bytes([10, 35]),
	(1, HELD_ITEM): u16(theirs), (0, HELD_ITEM): u16(mine), **edits}, flags=flags)
	for i, (name, (theirs, mine, edits)) in enumerate(HELD.items()) for beside in (SPLASH, TACKLE) for flags in (1, 5, 7) for k in range(2)})

# Flag 2's test of who moves first, where both have the same speed (battle.md, The AI's order test): Soft-Boiled, Wring Out, Memento, Leaf Storm,
# Dig, Bounce, Metal Burst and Scary Face beside Tackle, the trainer's Pokemon at four places of its 200 HP.
EVEN = {(b, SPEED): u16(50) for b in (0, 1)}
CASES.update({f"even-{move}-{hp}-{k}": Case(TRAINER, seed(0x74000000, move, k, hp), None, 3, {
	**LONG, **EVEN, **player_move(SPLASH), **theirs(move), (1, HP): u16(hp)}, flags=0x07)
	for move in (135, 378, 262, 437, 91, 340, 368, 184) for hp in (90, 130, 170, 200) for k in range(3)})
# Flag 0's ability guess with Fling (374), nothing held: at a Geodude (74: Rock Head or Sturdy) and a Muk (89: Stench or Sticky Hold).
CASES.update({f"flingguess-{species}-{flags}-{k}": Case(TRAINER, seed(0x74800000, species, k, flags), None, 3, {
	**LONG, **player_move(SPLASH), **theirs(374), (0, 0x00): u16(species), (0, TYPES): bytes(types), (0, ABILITY): bytes([ability])}, flags=flags)
	for species, types, ability in ((74, (5, 4), 69), (89, (3, 3), 1)) for flags in (0x01, 0x07) for k in range(4)})
# Dig and Bounce at equal speeds with nothing but them to choose: by a trainer's under flag sets, and by a wild one.
CASES.update({f"evenly-{move}-{name}-{k}": Case(start, seed(0x74400000, move, k, flags), None, 4, {
	**LONG, **EVEN, **player_move(SPLASH), (1, 0x0C): u16(move) * 2, (1, 0x2C): bytes([10, 10])}, flags=flags)
	for move in (91, 340) for name, start, flags in (("none", TRAINER, 0), ("one", TRAINER, 1), ("two", TRAINER, 7), ("wild", WILD, 0)) for k in range(2)})
