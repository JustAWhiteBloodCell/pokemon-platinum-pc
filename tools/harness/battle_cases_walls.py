"""battle_turns.py's cases of a move at a battler behind a substitute, one move an effect (battle-moves-3.md, What a
substitute keeps off). The wild Pokémon stands behind one that is there as the case begins, with 60 HP or with 1, so the hit breaks it."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (ABILITY, Case, CONDITION, FEMALE_FOE, HELD_ITEM, HP, LONG, MALE, MAX_HP, player_move, SPEED, STATUS, SUBSTITUTE_HP, TRAINER, TWO,  # noqa: E402
                         TYPES, u16, u32, WILD)

CASES: dict[str, Case] = {}

TACKLE = 33
GROUND = (42, 73, 126, 147, 256)   # the effects whose move here is of type Ground: the wild one loses its Flying
STANDS = 0x01000000   # the condition word's substitute bit
# The effect's number, and a move that has it; of those with a chance, the one with the highest.
MOVES = {
	147: 89, 257: 57, 69: 249, 1: 79, 2: 188, 3: 202, 4: 257, 5: 58, 6: 192, 7: 120, 17: 129, 18: 45, 19: 43, 20: 81, 23: 28, 24: 230,
	27: 37, 28: 46, 29: 154, 31: 157, 33: 92, 36: 161, 38: 12, 40: 162, 41: 82, 42: 328, 43: 75, 44: 24, 45: 26, 48: 36, 49: 109,
	58: 204, 59: 103, 60: 184, 62: 319, 66: 77, 67: 86, 68: 62, 70: 196, 71: 296, 72: 295, 73: 189, 76: 223, 78: 233, 80: 63, 81: 99,
	82: 102, 84: 73, 86: 50, 87: 69, 88: 149, 90: 227, 91: 220, 95: 166, 99: 175, 100: 180, 101: 206, 103: 98, 105: 168, 106: 212, 109: 174,
	113: 193, 117: 205, 118: 207, 119: 210, 120: 213, 121: 216, 123: 218, 125: 221, 126: 222, 128: 228, 129: 229, 130: 49, 135: 237,
	138: 211, 139: 232, 140: 246, 143: 244, 146: 239, 149: 16, 150: 23, 151: 76, 152: 87, 154: 251, 158: 252, 159: 253, 165: 259, 167: 261,
	168: 262, 175: 269, 178: 272, 185: 279, 186: 280, 187: 281, 188: 282, 189: 283, 190: 323, 196: 67, 198: 38, 202: 305, 204: 315, 205: 321,
	207: 327, 209: 440, 216: 357, 217: 358, 218: 359, 219: 360, 221: 362, 223: 364, 224: 365, 228: 369, 229: 370, 230: 371, 231: 372,
	232: 373, 237: 378, 243: 384, 244: 385, 245: 386, 247: 388, 248: 389, 253: 394, 256: 91, 260: 59, 261: 250, 263: 340, 265: 445, 267: 448,
	269: 457, 273: 424, 274: 423, 275: 422, 276: 451,
}
WALLS = {"stands": 60, "breaks": 1}
CASES.update({f"wall-{effect}-{name}-{k}": Case(
	WILD, (0xD0000000 + 0x3D4C5B7 * k + 0x51F2B3 * effect + 0x1357 * i) & 0xFFFFFFFF, None, 3,
	{**LONG, (0, SPEED): u16(200), **player_move(move), (1, 0x0C): u16(TACKLE) + u16(0) * 3, (1, 0x2C): bytes([35, 0, 0, 0]),
	 (1, CONDITION): u32(STANDS), (1, SUBSTITUTE_HP): u16(hp),
	 **({(1, TYPES): bytes([0, 0])} if effect in GROUND else {})})
	for effect, move in MOVES.items() for i, (name, hp) in enumerate(WALLS.items()) for k in range(2 - i)})
# The moves that need something more: a slower user that answers a hit, a sleeper, an item, or a turn away first.
ASLEEP = 4
SPECIAL = {
	89: (68, {(0, SPEED): u16(1)}), 227: (368, {(0, SPEED): u16(1)}), 8: (138, {(1, STATUS): u16(ASLEEP)}),
	92: (173, {(0, STATUS): u16(ASLEEP)}), 148: (248, {}), 155: (19, {}), 255: (291, {}), 272: (467, {}),
	222: (363, {(0, HELD_ITEM): u16(168)}), 233: (374, {(0, HELD_ITEM): u16(217)}),
	120: (213, {**MALE, **FEMALE_FOE}),
}
CASES.update({f"wall2-{effect}-{name}-{k}": Case(
	WILD, (0xD8000000 + 0x3D4C5B7 * k + 0x51F2B3 * effect + 0x1357 * i) & 0xFFFFFFFF, None, 4,
	{**LONG, (0, SPEED): u16(200), **player_move(move), (1, 0x0C): u16(TACKLE) + u16(0) * 3, (1, 0x2C): bytes([35, 0, 0, 0]),
	 (1, CONDITION): u32(STANDS), (1, SUBSTITUTE_HP): u16(hp), **extra})
	for effect, (move, extra) in SPECIAL.items() for i, (name, hp) in enumerate(WALLS.items()) for k in range(2 - i)})
# The trainer's choice between Tackle and a move of each effect, at the player's behind a substitute.
SPLASH = 150
AI_EFFECTS = (1, 18, 19, 20, 23, 24, 28, 33, 38, 49, 58, 59, 60, 62, 66, 67, 82, 84, 86, 90, 91, 106, 109, 113, 118, 119, 120, 143, 158,
              165, 167, 175, 178, 187, 189, 205, 219, 232, 243, 244, 247, 2, 4, 5, 6, 17, 31, 42, 43, 48, 76, 103, 126, 147, 257)
AI_SPLASH = {**LONG, **player_move(SPLASH), (0, SPEED): u16(200)}
CASES.update({f"wallai-{effect}-{k}": Case(
	TRAINER, (0xDA000000 + 0x3D4C5B7 * k + 0x51F2B3 * effect) & 0xFFFFFFFF, None, 3,
	{**AI_SPLASH, (1, 0x0C): u16(TACKLE) + u16(MOVES[effect]) + u16(0) * 2, (1, 0x2C): bytes([35, 20, 0, 0]),
	 (0, CONDITION): u32(STANDS), (0, SUBSTITUTE_HP): u16(150)}, flags=0x07)
	for effect in AI_EFFECTS for k in range(2)})
# The same behind its own substitute: Substitute, Swords Dance, Recover, Light Screen, Growl, Protect.
CASES.update({f"wallown-{move}-{k}": Case(
	TRAINER, (0xDC000000 + 0x3D4C5B7 * k + 0x51F2B3 * move) & 0xFFFFFFFF, None, 3,
	{**AI_SPLASH, (1, 0x0C): u16(TACKLE) + u16(move) + u16(0) * 2, (1, 0x2C): bytes([35, 20, 0, 0]),
	 (1, CONDITION): u32(STANDS), (1, SUBSTITUTE_HP): u16(150)}, flags=0x07)
	for move in (164, 14, 105, 113, 45, 182) for k in range(2)})
# Baton Pass from behind one, on each side; then a turn at the one that came in.
BATON = 226
CASES.update({f"wallpass-{k}": Case(
	TRAINER, 0xDD000000 + 0x3D4C5B7 * k, None, 3,
	{**LONG, **player_move(BATON, 20), (1, 0x0C): u16(TACKLE) + u16(0) * 3, (0, CONDITION): u32(STANDS), (0, SUBSTITUTE_HP): u16(150)},
	switch="baton", flags=1, player_hp=(200, 200), mine=((390, (TACKLE,)),)) for k in range(2)})
# With 4 HP left, which one Tackle does not take and two do: that the HP go with it.
CASES.update({f"wallpass-low-{k}": Case(
	TRAINER, 0xDF000000 + 0x3D4C5B7 * k, None, 4,
	{**LONG, **player_move(BATON, 20), (1, 0x0C): u16(TACKLE) + u16(0) * 3, (0, CONDITION): u32(STANDS), (0, SUBSTITUTE_HP): u16(4)},
	switch="baton", flags=1, player_hp=(200, 200), mine=((390, (TACKLE,)),)) for k in range(2)})
CASES.update({f"wallpass-foe-{k}": Case(
	TRAINER, 0xDE000000 + 0x3D4C5B7 * k, 0, 3,
	{**LONG, (1, 0x0C): u16(BATON) + u16(TACKLE) + u16(0) * 2, (1, 0x2C): bytes([20, 30]), (1, CONDITION): u32(STANDS),
	 (1, SUBSTITUTE_HP): u16(150)},
	switch="enemy", flags=0, player_hp=(200, 200), reserves=((390, (TACKLE,)), (19, (TACKLE,)))) for k in range(2)})
# The trainer's Thunder Wave beside Tackle under flag 2, by who is faster and by the HP of its target.
WAVE = 86
CASES.update({f"waveai-{order}-{hp}-{k}": Case(
	TRAINER, (0xE0000000 + 0x3D4C5B7 * k + 0x51F2B3 * hp + 0x100000 * i) & 0xFFFFFFFF, None, 3,
	{**LONG, **player_move(SPLASH), (0, HP): u16(hp), (0, SPEED): u16(speed), (1, SPEED): u16(80),
	 (1, 0x0C): u16(TACKLE) + u16(WAVE) + u16(0) * 2, (1, 0x2C): bytes([35, 20, 0, 0])}, flags=0x04)
	for i, (order, speed) in enumerate({"slower": 200, "faster": 20, "tie": 80}.items()) for hp in (200, 120, 50) for k in range(4)})
# The moves that end their user in a wild battle, read at the battle's end.
CASES.update({f"wallend-{effect}-{name}-{k}": Case(
	WILD, (0xE4000000 + 0x3D4C5B7 * k + 0x51F2B3 * effect + 0x1357 * i) & 0xFFFFFFFF, None, 2,
	{**LONG, (0, SPEED): u16(200), **player_move(MOVES[effect]), (1, 0x0C): u16(TACKLE) + u16(0) * 3, (1, 0x2C): bytes([35, 0, 0, 0]),
	 (1, CONDITION): u32(STANDS), (1, SUBSTITUTE_HP): u16(hp)}, closing=True)
	for effect in (7, 168) for i, (name, hp) in enumerate(WALLS.items()) for k in range(2)})
# The trainer's Substitute beside Tackle, by its own HP; and at full HP after each move of the player's that the choice
# reads: Hypnosis, Toxic, Thunder Wave, Will-O-Wisp, Confuse Ray, Leech Seed, and Growl, which it does not.
SUBSTITUTE = 164
CHOOSER = {**LONG, (1, 0x0C): u16(TACKLE) + u16(SUBSTITUTE) + u16(0) * 2, (1, 0x2C): bytes([35, 10, 0, 0])}
CASES.update({f"subai{flags}-{hp}-{k}": Case(
	TRAINER, (0xE8000000 + 0x3D4C5B7 * k + 0x51F2B3 * hp + 0x100000 * flags) & 0xFFFFFFFF, None, 3,
	{**CHOOSER, **player_move(SPLASH), (0, SPEED): u16(20), (1, SPEED): u16(80), (1, HP): u16(hp)}, flags=flags)
	for flags in (0x01, 0x04, 0x07) for hp in (200, 170, 120, 90, 50) for k in range(3)})
CASES.update({f"subai-{order}-{move}-{k}": Case(
	TRAINER, (0xEC000000 + 0x3D4C5B7 * k + 0x51F2B3 * move + 0x1357 * i) & 0xFFFFFFFF, None, 4,
	{**CHOOSER, **player_move(move), (0, SPEED): u16(speed), (1, SPEED): u16(80)}, flags=0x04)
	for i, (order, speed) in enumerate({"faster": 20, "slower": 200}.items()) for move in (95, 92, 86, 261, 109, 73, 45)
	for k in range(3)})

# What was left of it: a Ghost's Curse, Bide let go, Last Resort, and Spit Up after Stockpile, by the wild Pokémon at the player's.
CURSE, BIDE, STOCKPILE, SPIT_UP, LAST_RESORT, PURSUIT, PRESSURE, GHOST = 174, 117, 254, 255, 387, 228, 46, 7
def last(name: str, base: int, i: int, edits: dict, state: str = WILD, seeds: int = 4, turns: int = 4, **more) -> dict:
	return {f"walllast-{name}-{k}": Case(state, (base + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF, None, turns, {**LONG, **edits}, **more) for k in range(seeds)}
def behind(battler: int, hp: int) -> dict:
	return {(battler, CONDITION): u32(STANDS), (battler, SUBSTITUTE_HP): u16(hp)}
def wild(*moves: int) -> dict:
	return {(1, 0x0C): b"".join(u16(m) for m in (moves + (0,) * 4)[:4]), (1, 0x2C): bytes([20 if m else 0 for m in (moves + (0,) * 4)[:4]])}
for i, (wall, hp) in enumerate(WALLS.items()):
	CASES.update(last(f"curse-{wall}", 0xD7000000, i, {**player_move(CURSE, 10), (0, TYPES): bytes([GHOST, GHOST]), **wild(SPLASH), **behind(1, hp)}, seeds=2))
	CASES.update(last(f"bide-{wall}", 0xD7100000, i, {**player_move(BIDE, 10), **wild(TACKLE), **behind(1, hp)}))
	CASES.update(last(f"spit-{wall}", 0xD7200000, i, {**player_move(SPLASH), **wild(STOCKPILE, SPIT_UP), **behind(0, hp)}, turns=6))
	CASES.update(last(f"resort-{wall}", 0xD7300000, i, {**player_move(SPLASH), **wild(TACKLE, LAST_RESORT), **behind(0, hp)}, turns=6))
CASES.update(last("bide-ghost", 0xD7180000, 0, {**player_move(BIDE, 10), **wild(TACKLE), (1, TYPES): bytes([GHOST, GHOST])}))
# Pursuit at the player's switch: at one behind a substitute, with Pressure, or that it fells, and by one with each status and confused.
CHASED = {"wall": behind(0, 60), "breaks": behind(0, 1), "pressure": {(0, ABILITY): bytes([PRESSURE])}, "felled": {(0, HP): u16(1)},
	"paralysed": {(1, STATUS): u32(0x40)}, "burned": {(1, STATUS): u32(0x10)}, "poisoned": {(1, STATUS): u32(8)}, "asleep": {(1, STATUS): u32(3)}, "frozen": {(1, STATUS): u32(0x20)},
	"confused": {(1, CONDITION): u32(4)}, "own": behind(1, 60)}
for i, (name, edits) in enumerate(CHASED.items()):
	CASES.update(last(f"pursuit-{name}", 0xD7400000, i, {**wild(PURSUIT), (0, MAX_HP): u16(200), (0, HP): u16(200), **edits}, state=TWO, switch="turn1", turns=3, settle=1500, seeds=6 if name in ("paralysed", "confused") else 3))
# The player's Pursuit at the trainer's switch, which a Perish Song at its end makes sure of.
CHASES = {"plain": {}, "wall": behind(1, 60), "breaks": behind(1, 1), "pressure": {(1, ABILITY): bytes([PRESSURE])}, "felled": {(1, HP): u16(1)},
	"paralysed": {(0, STATUS): u32(0x40)}, "confused": {(0, CONDITION): u32(4)}}
for i, (name, edits) in enumerate(CHASES.items()):
	for count, reserves in ((1, ((390, (TACKLE,)),)), (2, ((129, (SPLASH,)), (4, (52,))))):
		CASES.update(last(f"chase-{name}{count}", 0xD7500000 + 0x80000 * count, i, {**player_move(PURSUIT, 20), **wild(TACKLE), (1, 0x80): u32(0x20), **edits}, state=TRAINER,
			switch="enemy", reserves=reserves, flags=1, player_hp=(200, 200), turns=3, seeds=3))
