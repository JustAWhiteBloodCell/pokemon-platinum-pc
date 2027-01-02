"""battle_turns.py's cases of the moves and the trainer AI's choices that Battleground, Stark Mountain and Route 224 still met unplayed:
Blaze Kick, Triple Kick, and a choice beside Nasty Plot, Destiny Bond, Thief, Encore, Roost, Magnet Rise, Toxic, Super Fang, Eruption,
Present and Haze (battle-moves-4.md); and Perish Song to its end against a trainer (battle-moves.md)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, Case, HELD_ITEM, HP, LONG, player_move, STATUS, TRAINER, u16, u32  # noqa: E402
from battle_cases_immune import EMBER, FIRE, foe, GRASS, GROUND, NORMAL, seed, TACKLE  # noqa: E402
from battle_cases_isles import add as isles, CASES as ISLES, FAST, knows, SLOW, SPLASH, typed  # noqa: E402

CASES: dict[str, Case] = {}
WATER, ROCK, GHOST, SPECIAL_STAGE = 11, 5, 7, 0x18 + 4


def add(kind: str, base: int, rows: dict, **more) -> None:
	isles(kind, base, rows, **more)
	for name in [n for n in ISLES if n.startswith(f"{kind}-")]:
		CASES[name] = ISLES.pop(name)._replace(closing=True)


def chooses(kind: str, base: int, rows: dict, seeds: int = 4, turns: int = 4, flags: int = 0x07, **more) -> None:
	"""name: (the trainer's moves, the player's, its HP of 200, the player's, edits)"""
	CASES.update({f"{kind}-{name}-{k}": Case(TRAINER, seed(base, i, k), None, turns,
		{**LONG, **knows(*moves), **player_move(mine, 30), (1, STATUS): u32(0), (1, HP): u16(own), (0, HP): u16(theirs), **edits}, flags=flags,
		player_hp=(theirs, 200), foe_hp=(own, 200, 0), **more) for i, (name, (moves, mine, own, theirs, edits)) in enumerate(rows.items()) for k in range(seeds)})


# The moves, by either side: Blaze Kick at a target it may burn and at one it may not; Triple Kick at plain, weak, immune and weaker ones.
BLAZE, TRIPLE, SUBSTITUTE, PROTECT = 299, 167, 164, 182
add("blaze", 0xD5000000, {"mine": (BLAZE, SPLASH, {}), "wild": (SPLASH, BLAZE, {}), "fire": (BLAZE, SPLASH, typed(1, FIRE)), "grass": (BLAZE, SPLASH, typed(1, GRASS)),
	"substitute": (BLAZE, SUBSTITUTE, {})}, seeds=6, turns=4)
add("triple", 0xD5100000, {"mine": (TRIPLE, SPLASH, {}), "wild": (SPLASH, TRIPLE, {}), "rock": (TRIPLE, SPLASH, typed(1, ROCK)), "ghost": (TRIPLE, SPLASH, typed(1, GHOST)),
	"substitute": (TRIPLE, SUBSTITUTE, {}), "protect": (TRIPLE, PROTECT, {}), "static": (TRIPLE, SPLASH, {(1, ABILITY): bytes([9])}),
	"dim": (TRIPLE, 28, {}), "last": (TRIPLE, SPLASH, {(1, HP): u16(12)}), "noguard": (TRIPLE, SPLASH, {(0, ABILITY): bytes([99])})}, seeds=5, turns=4)

# The trainer's choices, under flags 0, 1 and 2.
PLOT, DANCE, BOND, THIEF, ENCORE, ROOST, RECOVER, RISE, TOXIC, SEED, FANG, ERUPTION, PRESENT, HAZE = 417, 14, 194, 168, 227, 355, 105, 393, 92, 73, 162, 284, 217, 114
chooses("plot-ai", 0xD5200000, {**{f"hp{hp}": ((EMBER, PLOT), SPLASH, hp, 200, {}) for hp in (200, 160, 100, 60)},
	"raised": ((EMBER, PLOT), SPLASH, 200, 200, {(1, SPECIAL_STAGE): bytes([9])}), "raised-hurt": ((EMBER, PLOT), SPLASH, 100, 200, {(1, SPECIAL_STAGE): bytes([9])}),
	"top": ((EMBER, PLOT), SPLASH, 200, 200, {(1, SPECIAL_STAGE): bytes([12])})}, seeds=5)
chooses("bond-ai", 0xD5300000, {f"{name}{hp}": ((TACKLE, BOND), SPLASH, hp, 200, speed) for name, speed in (("fast", SLOW), ("slow", FAST))
	for hp in (200, 140, 100, 60)}, seeds=5)
LEFTOVERS, ORAN, SCARF = 234, 155, 287
chooses("thief-ai", 0xD5400000, {"none": ((TACKLE, THIEF), SPLASH, 200, 200, {}), "unseen": ((TACKLE, THIEF), SPLASH, 200, 200, {(0, HELD_ITEM): u16(SCARF)}),
	"seen": ((TACKLE, THIEF), SPLASH, 200, 120, {(0, HELD_ITEM): u16(LEFTOVERS)}), "berry": ((TACKLE, THIEF), SPLASH, 200, 120, {(0, HELD_ITEM): u16(ORAN)})}, seeds=6)
chooses("encore-ai", 0xD5500000, {f"{name}-{kind}": ((TACKLE, ENCORE), mine, 200, 200, speed) for name, speed in (("fast", SLOW), ("slow", FAST))
	for kind, mine in (("dance", DANCE), ("splash", SPLASH), ("tackle", TACKLE), ("recover", RECOVER))}, seeds=5)
chooses("roost-ai", 0xD5600000, {f"{name}{hp}": ((TACKLE, ROOST), SPLASH, hp, 200, speed) for name, speed in (("fast", SLOW), ("slow", FAST))
	for hp in (200, 160, 100)}, seeds=5)
chooses("rise-ai", 0xD5700000, {"well": ((TACKLE, RISE), SPLASH, 200, 200, {}), "low": ((TACKLE, RISE), SPLASH, 80, 200, {}),
	"ground": ((TACKLE, RISE), SPLASH, 200, 200, typed(0, GROUND)), "seen": ((TACKLE, RISE), 89, 200, 200, {})}, seeds=6)
chooses("stall-ai", 0xD5800000, {f"{name}-{kind}{own}-{theirs}": (moves, SPLASH, own, theirs, {}) for name, lays in (("toxic", TOXIC), ("seed", SEED))
	for kind, moves in (("both", (TACKLE, lays, PROTECT)), ("alone", (lays, PROTECT))) for own, theirs in ((200, 200), (90, 200), (200, 90))}, seeds=4, turns=3)
chooses("fang-ai", 0xD5900000, {"well": ((TACKLE, FANG), SPLASH, 200, 180, {}), "half": ((TACKLE, FANG), SPLASH, 200, 100, {}),
	"ghost": ((TACKLE, FANG, EMBER), SPLASH, 200, 180, typed(0, GHOST)), "ghost-half": ((TACKLE, FANG, EMBER), SPLASH, 200, 90, typed(0, GHOST))}, seeds=5)
chooses("spout-ai", 0xD5A00000, {f"{name}{theirs}": ((TACKLE, ERUPTION), SPLASH, 200, theirs, speed) for name, speed in (("fast", SLOW), ("slow", FAST))
	for theirs in (200, 120, 90)} | {"water": ((TACKLE, ERUPTION), SPLASH, 200, 200, typed(0, WATER)), "low": ((TACKLE, ERUPTION), SPLASH, 40, 120, SLOW)}, seeds=4)
chooses("present-ai", 0xD5B00000, {"plain": ((TACKLE, PRESENT), SPLASH, 200, 200, {}), "weak": ((28, PRESENT), SPLASH, 200, 200, {}),
	"ghost": ((EMBER, PRESENT), SPLASH, 200, 200, typed(0, GHOST)), "low": ((TACKLE, PRESENT), SPLASH, 200, 40, {})}, seeds=5)
chooses("haze-ai", 0xD5C00000, {"none": ((TACKLE, HAZE), SPLASH, 200, 200, {}), "theirs": ((TACKLE, HAZE), DANCE, 200, 200, {}),
	"mine": ((TACKLE, HAZE), 45, 200, 200, {}), "hurt": ((TACKLE, HAZE), DANCE, 80, 200, {})}, seeds=6)
# Haze by how far each side's stages are, each row with a lowered stage of the trainer's so that flag 0 lets it pass.
ATTACK_STAGE, DEFENCE_STAGE = 0x18 + 1, 0x18 + 2
def stages(own: int, theirs: int) -> dict:
	"""The trainer's Defence and the player's, past its Attack of one below."""
	return {(1, ATTACK_STAGE): bytes([5]), (1, DEFENCE_STAGE): bytes([own]), (0, DEFENCE_STAGE): bytes([theirs])}
chooses("haze-far", 0xD5F00000, {f"{own}-{theirs}": ((TACKLE, HAZE), SPLASH, 200, 200, stages(own, theirs)) for own, theirs in
	((6, 6), (3, 6), (4, 6), (8, 6), (9, 6), (6, 3), (6, 4), (6, 8), (6, 9), (9, 9), (3, 3), (9, 3))}, seeds=8, turns=1)
chooses("blaze-ai", 0xD5D00000, {"plain": ((TACKLE, BLAZE), SPLASH, 200, 200, typed(0, NORMAL)), "grass": ((TACKLE, BLAZE), SPLASH, 200, 200, typed(0, GRASS)),
	"water": ((TACKLE, BLAZE), SPLASH, 200, 200, typed(0, WATER))}, seeds=6)
chooses("triple-ai", 0xD5E00000, {"plain": ((TACKLE, TRIPLE), SPLASH, 200, 200, typed(0, NORMAL)), "low": ((SPLASH, TRIPLE), SPLASH, 200, 12, typed(0, NORMAL)),
	"rock": ((EMBER, TRIPLE), SPLASH, 200, 200, typed(0, ROCK)), "ghost": ((EMBER, TRIPLE), SPLASH, 200, 200, typed(0, GHOST))}, seeds=6)

# Perish Song (195) by the player, to its end, in a single trainer battle: the trainer with a member or two left, which it switches to, or held
# there (Mean Look's bit, or Ingrain's) so that its own falls; both falling, with a member left on neither side, on one or on both.
SONG, SOUNDPROOF, CONDITION_WORD, EFFECT_WORD = 195, 43, 0x70, 0x80
SONG_ONE, SONG_TWO = ((16, (TACKLE,)),), ((129, (SPLASH,)), (4, (EMBER,)))
SONG_MINE = ((387, (TACKLE,)),)
SONG_HELD, SONG_SOUND = {(1, CONDITION_WORD): u32(0x04000000)}, {(0, ABILITY): bytes([SOUNDPROOF])}
SONG_ENDS = {"out-one": (SONG_SOUND, {"reserves": SONG_ONE, "switch": "enemy"}), "out-two": (SONG_SOUND, {"reserves": SONG_TWO, "switch": "enemy"}),
	"held": ({**SONG_SOUND, **SONG_HELD}, {"reserves": SONG_TWO, "switch": "enemy"}),
	"rooted": ({**SONG_SOUND, (1, EFFECT_WORD): u32(0x400)}, {"reserves": SONG_ONE, "switch": "enemy"}),
	"mine": ({(1, ABILITY): bytes([SOUNDPROOF])}, {"mine": SONG_MINE, "switch": "faint", "send_after": 1000}),
	"both-none": ({}, {"closing": True}), "both-mine": ({}, {"mine": SONG_MINE, "closing": True}),
	"both-foe": (SONG_HELD, {"reserves": SONG_ONE, "closing": True}),
	"both-next": (SONG_HELD, {"reserves": SONG_ONE, "mine": SONG_MINE, "switch": "faint", "send_after": 1000})}
CASES.update({f"song-{name}-{k}": Case(TRAINER, seed(0xD6000000, i, k), None if name.startswith("out") else 0, 6, {**LONG, **foe(TACKLE), **player_move(SONG, 5), **edits}, flags=1,
	player_hp=(200, 200), **more) for i, (name, (edits, more)) in enumerate(SONG_ENDS.items()) for k in range(4)})
