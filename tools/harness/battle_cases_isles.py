"""battle_turns.py's cases of what the routes past the League met that the engine did not play: Spikes, Healing Wish, Color Change and
Tinted Lens (battle-moves-3.md; battle.md, Abilities)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, Case, CONDITION, HELD_ITEM, HP, LONG, PAIR, player_move, SPEED, STATUS, TRAINER, TYPES, u16, u32, WILD  # noqa: E402
from battle_cases_ai import CONFUSED_LEAD  # noqa: E402
from battle_cases_immune import EMBER, foe, seed, TACKLE  # noqa: E402

SPLASH, SPIKES, TOXIC_SPIKES, ROAR, RAPID_SPIN = 150, 191, 390, 46, 229
FAST, SLOW = {(0, SPEED): u16(100), (1, SPEED): u16(20)}, {(0, SPEED): u16(5), (1, SPEED): u16(20)}
CASES: dict[str, Case] = {}


def add(kind: str, base: int, rows: dict, seeds: int = 2, turns: int = 2, state: str = WILD, **more) -> None:
	"""name: (the player's move, the foe's, edits)"""
	CASES.update({f"{kind}-{name}-{k}": Case(state, seed(base, i, k), None, turns, {**LONG, **foe(theirs), **player_move(mine), **edits}, **more)
		for i, (name, (mine, theirs, edits)) in enumerate(rows.items()) for k in range(seeds)})


def knows(*moves: int) -> dict:
	"""The trainer's with these moves."""
	return {(1, 0x0C): b"".join(u16(m) for m in (*moves, 0, 0, 0, 0)[:4]), (1, 0x2C): bytes([20, 20, 20, 20])}


# Spikes: laid four times by each side; onto a side where its target has knocked itself out; by the trainer, with the player's second
# member and with none, and beside Roar; cleared by Rapid Spin.
add("spikes-lay", 0xD3000000, {"mine": (SPIKES, TACKLE, {}), "wild": (SPLASH, SPIKES, {}), "slow": (SPIKES, TACKLE, SLOW)}, turns=5)
CASES.update({f"spikes-in{k}": Case(TRAINER, seed(0xD3100000, 0, k), None, 6, {**player_move(SPIKES, 20), **CONFUSED_LEAD}, switch="enemy")
	for k in range(8)})
CASES.update({f"spikes-ai{flags}-{name}-{k}": Case(TRAINER, seed(0xD3200000, i * 2 + flags, k), None, 7, {**LONG, **knows(*moves)}, mine=mine, flags=flags)
	for flags in (0x01, 0x03) for i, (name, moves, mine) in enumerate((
		("bench", (TACKLE, SPIKES), ((390, (TACKLE,)),)), ("alone", (TACKLE, SPIKES), ()), ("roar", (TACKLE, SPIKES, ROAR), ())))
	for k in range(4)})
CASES.update({f"spikes-spin-{k}": Case(WILD, seed(0xD3300000, 0, k), None, 2, {**LONG, **foe(SPLASH), **player_move(RAPID_SPIN)}, hazards=((0, True, 1, 2),))
	for k in range(2)})

# Healing Wish: by the player, whose next is hurt, burnt or whole, onto hazards, and with nobody behind; by the trainer's.
HEALING_WISH, BURN, POISON = 361, 0x10, 0x08
HURT, BEHIND = (60, 200, BURN), ((390, (TACKLE,)), (387, (TACKLE,)))
WHOLE = {(0, STATUS): u32(0)}
CASES.update({f"hwish-{name}-{k}": Case(TRAINER, seed(0xD3400000, i, k), None, 3, {**LONG, **foe(theirs), **player_move(HEALING_WISH, 10), **WHOLE, **edits},
	switch="wish", flags=1, player_hp=hp, mine=BEHIND, hazards=hazards)
	for i, (name, theirs, edits, hp, hazards) in enumerate((
		("fast", TACKLE, FAST, HURT, ()), ("slow", TACKLE, SLOW, HURT, ()), ("whole", TACKLE, FAST, (200, 200, 0), ()), ("splash", SPLASH, FAST, HURT, ()),
		("rocks", TACKLE, FAST, HURT, ((0, True, 0),)), ("toxic", SPLASH, FAST, HURT, ((0, False, 1),)), ("all", SPLASH, FAST, HURT, ((0, True, 2, 3),))))
	for k in range(3)})
add("hwish-alone", 0xD3500000, {"mine": (HEALING_WISH, TACKLE, FAST), "wild": (SPLASH, HEALING_WISH, FAST)}, turns=1)
FOES_BEHIND = ((16, (TACKLE,)), (19, (TACKLE,)))
CASES.update({f"hwish-foe-{name}-{k}": Case(TRAINER, seed(0xD3600000, i, k), 0, 2, {**LONG, **foe(HEALING_WISH), **player_move(mine), (1, STATUS): u32(0), **edits},
	switch="enemy", flags=0, player_hp=(200, 200), foe_hp=(60, 200, POISON), reserves=FOES_BEHIND, hazards=hazards)
	for i, (name, mine, edits, hazards) in enumerate((("fast", TACKLE, SLOW, ()), ("slow", TACKLE, FAST, ()), ("rocks", SPLASH, SLOW, ((1, True, 0),))))
	for k in range(3)})
# The trainer's choice of it beside Tackle: with its next hurt and whole, and at three HP of its own.
CASES.update({f"hwish-ai{flags}-{name}{hp}-{k}": Case(TRAINER, seed(0xD3700000, i * 8 + j * 2 + flags // 7, k), None, 4,
	{**LONG, **knows(TACKLE, HEALING_WISH), (1, HP): u16(hp), (1, STATUS): u32(0), **speeds},
	switch="enemy", flags=flags, player_hp=(200, 200), foe_hp=behind, reserves=FOES_BEHIND)
	for flags in (0x01, 0x07) for i, (name, behind, speeds) in enumerate((("hurt", (60, 200, 0), FAST), ("whole", (200, 200, 0), FAST), ("quick", (60, 200, 0), SLOW)))
	for j, hp in enumerate((190, 120, 50)) for k in range(4)})

# Color Change, held by the wild one and by the player's.
COLOUR, NORMALIZE, NORMAL, ROCK, STEEL, FIRE, WATER, GRASS = 16, 96, 0, 5, 8, 10, 11, 12
WATER_GUN, DOUBLE_SLAP, SONIC_BOOM, HIDDEN_POWER, STRUGGLE, FURY_ATTACK, GROWL = 55, 3, 49, 237, 165, 31, 45
HOLDS, MINE = {(1, ABILITY): bytes([COLOUR])}, {(0, ABILITY): bytes([COLOUR])}


def typed(who: int, *types: int) -> dict:
	return {(who, TYPES): bytes([types[0], types[-1]])}


add("colour", 0xD3800000, {
	"water": (WATER_GUN, SPLASH, HOLDS), "ember": (EMBER, TACKLE, {**HOLDS, **typed(1, GRASS)}), "tackle": (TACKLE, TACKLE, {**HOLDS, **typed(1, FIRE)}),
	"one": (WATER_GUN, SPLASH, {**HOLDS, **typed(1, WATER, FIRE)}), "strikes": (DOUBLE_SLAP, SPLASH, {**HOLDS, **typed(1, WATER)}),
	"fixed": (SONIC_BOOM, SPLASH, {**HOLDS, **typed(1, WATER)}), "hidden": (HIDDEN_POWER, SPLASH, HOLDS), "growl": (GROWL, SPLASH, {**HOLDS, **typed(1, WATER)}),
	"normalize": (WATER_GUN, SPLASH, {**HOLDS, **typed(1, WATER), (0, ABILITY): bytes([NORMALIZE])}),
	"struggle": (TACKLE, SPLASH, {**HOLDS, **typed(1, WATER), (0, 0x2C): bytes(4)}), "mine": (SPLASH, EMBER, MINE), "own": (WATER_GUN, TACKLE, {**MINE, **typed(0, GRASS)}),
	"confused": (SPLASH, TACKLE, {**HOLDS, **typed(1, WATER), (1, CONDITION): u32(4)}), "substitute": (WATER_GUN, 164, {**HOLDS, **SLOW})}, seeds=3, turns=3)
CASES.update({f"colour-ai{flags}-{k}": Case(TRAINER, seed(0xD3900000, flags, k), None, 5, {**LONG, **MINE, **player_move(SPLASH), **knows(TACKLE, EMBER, WATER_GUN)}, flags=flags)
	for flags in (0x01, 0x07) for k in range(5)})

# Tinted Lens: at half, a quarter, evenly, twice, and fixed damage; with an item that raises the hit; the trainer's estimate.
TINTED = 110
LENS, LENS_FOE = {(0, ABILITY): bytes([TINTED])}, {(1, ABILITY): bytes([TINTED])}
add("tinted", 0xD3A00000, {
	"half": (TACKLE, SPLASH, {**LENS, **typed(1, ROCK)}), "quarter": (TACKLE, SPLASH, {**LENS, **typed(1, ROCK, STEEL)}),
	"even": (TACKLE, SPLASH, LENS), "twice": (WATER_GUN, SPLASH, {**LENS, **typed(1, FIRE)}), "fixed": (SONIC_BOOM, SPLASH, {**LENS, **typed(1, ROCK)}),
	"ember": (EMBER, SPLASH, {**LENS, **typed(1, WATER)}), "filter": (EMBER, SPLASH, {**LENS, **typed(1, WATER, GRASS)}),
	"orb": (TACKLE, SPLASH, {**LENS, **typed(1, ROCK), (0, HELD_ITEM): u16(270)}), "strikes": (FURY_ATTACK, SPLASH, {**LENS, **typed(1, STEEL)}),
	"wild": (SPLASH, EMBER, {**LENS_FOE, **typed(0, WATER)})}, seeds=3, turns=3)
CASES.update({f"tinted-ai{flags}-{k}": Case(TRAINER, seed(0xD3B00000, flags, k), None, 5,
	{**LONG, **player_move(SPLASH), **typed(0, ROCK), **knows(TACKLE, EMBER, WATER_GUN), **LENS_FOE}, flags=flags) for flags in (0x01, 0x07) for k in range(5)})
CASES = {name: case if case.switch or case.state != WILD else case._replace(closing=True) for name, case in CASES.items()}
