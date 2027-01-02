"""battle_turns.py's cases of four moves the trainers of Stark Mountain and the routes beside it use: Gastro Acid, Snatch, Grudge and Psycho
Shift (battle-moves-3.md)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import ABILITY, Case, CONDITION, HP, LONG, MAX_HP, MOVE_EFFECTS, PAIR, player_move, STATUS, TRAINER, u16, u32, WILD  # noqa: E402
from battle_cases_immune import EMBER, foe, seed, TACKLE  # noqa: E402
from battle_cases_isles import add as isles, CASES as ISLES, FAST, FOES_BEHIND, knows, SLOW, ROAR, SPLASH, STRUGGLE, typed  # noqa: E402

CASES: dict[str, Case] = {}


def add(kind: str, base: int, rows: dict, **more) -> None:
	isles(kind, base, rows, **more)
	for name in [n for n in ISLES if n.startswith(f"{kind}-")]:
		case = ISLES.pop(name)
		CASES[name] = case if case.switch or case.state != WILD else case._replace(closing=True)


def pair(*moves: int) -> dict:
	"""The player's with these moves; it uses the first."""
	return {(0, 0x0C): b"".join(u16(m) for m in (*moves, 0, 0, 0, 0)[:4]), (0, 0x2C): bytes([20, 20, 20, 20])}


def has(who: int, ability: int) -> dict:
	return {(who, ABILITY): bytes([ability])}


# Gastro Acid, by the wild one between its hits at an ability of the player's that changes them, and by the player at the wild one's.
GASTRO, EARTHQUAKE, SUBSTITUTE, WORRY_SEED, ROLE_PLAY, BATON = 380, 89, 164, 388, 272, 226
LEVITATE, THICK_FAT, STATIC, SPEED_BOOST, PRESSURE, GUTS, TRUANT, MULTITYPE, SHED, HUGE_POWER, INSOMNIA = 26, 47, 9, 3, 46, 62, 54, 121, 61, 37, 15
BURNED = 0x10
add("gastro", 0xD4000000, {
	"levitate": (SPLASH, TACKLE, {**has(0, LEVITATE), **knows(GASTRO, EARTHQUAKE)}), "fat": (SPLASH, TACKLE, {**has(0, THICK_FAT), **knows(GASTRO, EMBER)}),
	"static": (SPLASH, TACKLE, {**has(0, STATIC), **knows(GASTRO, TACKLE)}), "boost": (SPLASH, TACKLE, {**has(0, SPEED_BOOST), **knows(GASTRO, TACKLE)}),
	"pressure": (SPLASH, TACKLE, {**has(0, PRESSURE), **knows(GASTRO, TACKLE)}), "huge": (TACKLE, TACKLE, {**has(0, HUGE_POWER), **knows(GASTRO, SPLASH)}),
	"guts": (TACKLE, TACKLE, {**has(0, GUTS), **knows(GASTRO, SPLASH), (0, STATUS): u32(BURNED)}),
	"truant": (TACKLE, TACKLE, {**has(0, TRUANT), **knows(GASTRO, SPLASH)}), "shed": (SPLASH, TACKLE, {**has(0, SHED), **knows(GASTRO, SPLASH), (0, STATUS): u32(BURNED)}),
	"substitute": (SUBSTITUTE, GASTRO, {}), "twice": (GASTRO, SPLASH, has(1, LEVITATE)), "multitype": (GASTRO, SPLASH, has(1, MULTITYPE)),
	"fast": (GASTRO, TACKLE, {**has(1, LEVITATE), **FAST}), "seed": (WORRY_SEED, GASTRO, {**has(1, LEVITATE), **SLOW}),
	"after-seed": (GASTRO, WORRY_SEED, {**has(1, LEVITATE), **SLOW}), "role": (ROLE_PLAY, GASTRO, {**has(1, LEVITATE), **has(0, THICK_FAT), **SLOW}),
	"at-role": (GASTRO, ROLE_PLAY, {**has(1, THICK_FAT), **has(0, LEVITATE)})}, seeds=3, turns=4)
# Kept by Baton Pass or not, gone with a switch; the trainer's choice of it by the target's HP.
CASES.update({f"gastro-{name}-{k}": Case(TRAINER, seed(0xD4100000, i, k), 0, 3, {**LONG, **foe(GASTRO), **has(0, LEVITATE), **player_move(move), **SLOW},
	switch=switch, flags=0, mine=((390, (TACKLE,), THICK_FAT),), player_hp=(200, 200))
	for i, (name, move, switch) in enumerate((("baton", BATON, "baton"), ("back", SPLASH, "turn1"))[:1]) for k in range(2)})
# Gone with a switch: the mark is written before the first turn.
CASES.update({f"gastro-gone-{k}": Case(PAIR, seed(0xD4F80000, 0, k), None, 3, {**LONG, **foe(TACKLE), (0, MOVE_EFFECTS): u32(0x200000)}, switch="turn1", flags=1,
	player_hp=(200, 200), mine=((390, (TACKLE,), THICK_FAT),)) for k in range(2)})
CASES.update({f"gastro-ai{flags}-{name}-{k}": Case(TRAINER, seed(0xD4200000, i * 8 + flags, k), None, 4,
	{**LONG, **knows(TACKLE, GASTRO), **has(0, ability), **player_move(SPLASH), (0, HP): u16(hp)}, flags=flags, player_hp=(hp, 200))
	for flags in (0x01, 0x07) for i, (name, ability, hp) in enumerate((("full", LEVITATE, 200), ("most", LEVITATE, 120), ("half", LEVITATE, 80), ("low", LEVITATE, 40),
		("insomnia", INSOMNIA, 200), ("truant", TRUANT, 200), ("run", 50, 200))) for k in range(4)})

# Snatch by the wild one before a move of each kind the player uses on itself, and by the player.
SNATCH = 289
SELFISH = {"dance": 14, "recover": 105, "screen": 113, "rest": 156, "substitute": SUBSTITUTE, "focus": 116, "growth": 74, "mind": 347, "safeguard": 219,
	"ingrain": 275, "charge": 268, "minimize": 107, "drum": 187, "bell": 215, "stockpile": 254, "wish": 273, "aqua": 392, "rise": 393, "mist": 54, "tailwind": 366,
	"conversion": 160, "psych": 244, "growl": 45, "tackle": TACKLE, "sand": 201, "acupressure": 367}
HALF = {(i, HP): u16(90) for i in (0, 1)}
add("snatch", 0xD4300000, {name: (move, SNATCH, HALF) for name, move in SELFISH.items()}, turns=2)
add("snatch-mine", 0xD4400000, {"dance": (SNATCH, 14, HALF), "tackle": (SNATCH, TACKLE, HALF), "both": (SNATCH, SNATCH, HALF), "recover": (SNATCH, 105, HALF),
	"pressure": (SNATCH, 14, {**HALF, **has(1, PRESSURE)}), "bare": (SNATCH, TACKLE, {**HALF, **has(1, PRESSURE)}), "pressed": (14, SNATCH, {**HALF, **has(0, PRESSURE)})}, turns=3)
CASES.update({f"snatch-ai{flags}-{name}-{k}": Case(TRAINER, seed(0xD4500000, i * 8 + flags, k), None, 5,
	{**LONG, **knows(TACKLE, SNATCH), **player_move(mine), (1, HP): u16(hp), **speeds}, flags=flags)
	for flags in (0x01, 0x07) for i, (name, mine, hp, speeds) in enumerate((
		("first", SPLASH, 200, SLOW), ("hurt", SPLASH, 90, SLOW), ("slow", SPLASH, 200, FAST), ("recover", 105, 200, FAST))) for k in range(5)})

# Grudge: the user falls to a hit, to Struggle, to several strikes, to its burn; a second use; the player's, felled by the foe.
GRUDGE, DOUBLE_SLAP, FAKE = 288, 3, {(1, HP): u16(1), (1, MAX_HP): u16(200)}
add("grudge", 0xD4600000, {
	"hit": (TACKLE, GRUDGE, {**SLOW, **FAKE}), "struggle": (TACKLE, GRUDGE, {**SLOW, **FAKE, (0, 0x2C): bytes(4)}), "strikes": (DOUBLE_SLAP, GRUDGE, {**SLOW, **FAKE}),
	"early": (TACKLE, GRUDGE, {**FAST, **FAKE}), "burn": (SPLASH, GRUDGE, {**FAKE, (1, STATUS): u32(BURNED)}), "twice": (SPLASH, GRUDGE, {}),
	"special": (EMBER, GRUDGE, {**SLOW, **FAKE})}, turns=3)
CASES.update({f"grudge-{name}-{k}": Case(TRAINER, seed(0xD4700000, i, k), None, 3, {**LONG, **knows(*moves), **pair(mine, SPLASH), **edits}, flags=flags, switch=switch,
	mine=() if switch == "enemy" else ((390, (TACKLE,)),), player_hp=(hp, 200), reserves=FOES_BEHIND if switch == "enemy" else (), settle=1500, tail=1500)
	for i, (name, mine, moves, edits, hp, flags, switch) in enumerate((
		("mine", GRUDGE, (TACKLE, TACKLE), FAST, 1, 0, "faint"), ("next", TACKLE, (GRUDGE,), {**SLOW, (1, HP): u16(1), (0, 0x2C): bytes([20, 0, 0, 0])}, 200, 0, "enemy"),
		("ai1", SPLASH, (TACKLE, GRUDGE), {}, 200, 1, ""), ("ai7", SPLASH, (TACKLE, GRUDGE), {}, 200, 7, "")))
	for k in range(4)})

# Psycho Shift: each status; what keeps it off; a target that has one; a user that has none; Synchronize.
SHIFT, PARALYSED, POISONED, TOXIC = 375, 0x40, 0x08, 0x80
SYNCHRONIZE, LIMBER, IMMUNITY, WATER_VEIL, SAFEGUARD = 28, 7, 17, 41, 219
POISON, STEEL, FIRE = 3, 8, 10


def ill(status: int) -> dict:
	return {(0, STATUS): u32(status)}


add("shift", 0xD4800000, {
	"burn": (SHIFT, SPLASH, ill(BURNED)), "poison": (SHIFT, SPLASH, ill(POISONED)), "toxic": (SHIFT, SPLASH, ill(TOXIC | 0x300)), "paralysis": (SHIFT, SPLASH, ill(PARALYSED)),
	"none": (SHIFT, SPLASH, {}), "both": (SHIFT, SPLASH, {**ill(BURNED), (1, STATUS): u32(POISONED)}), "fire": (SHIFT, SPLASH, {**ill(BURNED), **typed(1, FIRE)}),
	"steel": (SHIFT, SPLASH, {**ill(POISONED), **typed(1, STEEL)}), "limber": (SHIFT, SPLASH, {**ill(PARALYSED), **has(1, LIMBER)}),
	"immune": (SHIFT, SPLASH, {**ill(POISONED), **has(1, IMMUNITY)}), "veil": (SHIFT, SPLASH, {**ill(BURNED), **has(1, WATER_VEIL)}),
	"sync": (SHIFT, SPLASH, {**ill(BURNED), **has(1, SYNCHRONIZE)}), "guard": (SHIFT, SAFEGUARD, {**ill(BURNED), **SLOW}),
	"substitute": (SHIFT, SUBSTITUTE, {**ill(BURNED), **SLOW})}, seeds=3)
CASES.update({f"shift-ai1-{name}-{k}": Case(TRAINER, seed(0xD4900000, i, k), None, 4, {**LONG, **knows(TACKLE, SHIFT), **player_move(SPLASH), **edits}, flags=1, foe_hp=(200, 200, own))
	for i, (name, own, edits) in enumerate((("none", 0, {}), ("burn", BURNED, {}), ("fire", BURNED, typed(0, FIRE)), ("veil", BURNED, has(0, WATER_VEIL)),
		("poison", POISONED, {}), ("steel", POISONED, typed(0, STEEL)), ("paralysis", PARALYSED, {}), ("limber", PARALYSED, has(0, LIMBER)), ("ill", BURNED, ill(POISONED))))
	for k in range(4)})

# Normalize: a move at a type its own would meet otherwise, its user's Normal type, Hidden Power, and a move that is no hit.
NORMALIZE, GHOST, GROUND, GRASS, THUNDER_WAVE, HIDDEN_POWER, WATER_GUN, NORMAL, ROCK = 96, 7, 4, 12, 86, 237, 55, 0, 5
add("normalize", 0xD4B00000, {
	"water": (WATER_GUN, SPLASH, typed(1, FIRE)), "ghost": (WATER_GUN, SPLASH, typed(1, GHOST)), "rock": (WATER_GUN, SPLASH, typed(1, ROCK)),
	"own": (WATER_GUN, SPLASH, {**typed(0, NORMAL), **typed(1, GRASS)}), "lost": (WATER_GUN, SPLASH, {**typed(0, 11), **typed(1, GRASS)}),
	"hidden": (HIDDEN_POWER, SPLASH, typed(1, ROCK)), "wave": (THUNDER_WAVE, SPLASH, typed(1, GROUND)), "wave-ghost": (THUNDER_WAVE, SPLASH, typed(1, GHOST)),
	"foe": (SPLASH, EMBER, {**typed(0, ROCK), **has(1, NORMALIZE)})}, seeds=3)
CASES = {n: c._replace(edits={**has(0, NORMALIZE), **c.edits} if n.startswith("normalize-") and "-foe-" not in n else c.edits) for n, c in CASES.items()}

# Healing Wish onto rocks again, before a foe that does nothing and one that hits after it.
from battle_cases_isles import BEHIND, HEALING_WISH, HURT, WHOLE  # noqa: E402
CASES.update({f"hwrocks-{name}-{k}": Case(TRAINER, seed(0xD4C00000, i, k), None, 3, {**LONG, **foe(theirs), **player_move(HEALING_WISH, 10), **WHOLE, **FAST},
	switch="wish", flags=1, player_hp=HURT, mine=BEHIND, hazards=hazards)
	for i, (name, theirs, hazards) in enumerate((("splash", SPLASH, ((0, True, 0),)), ("tackle", TACKLE, ((0, True, 0),)), ("toxic", TACKLE, ((0, False, 1),)),
		("spikes", TACKLE, ((0, False, 0, 1),)))) for k in range(3)})
# Flag 2's Healing Wish at low HP, with and without a super-effective move of its own and a stronger member behind it.
CASES.update({f"hwlow-{name}{hp}-{k}": Case(TRAINER, seed(0xD4D00000, i * 2 + j, k), None, 5,
	{**LONG, **knows(own, HEALING_WISH), (1, HP): u16(hp), (1, STATUS): u32(0), **FAST}, switch="enemy", flags=0x07, player_hp=(200, 200), foe_hp=(200, 200, 0),
	reserves=((16, (theirs,)),))
	for i, (name, own, theirs) in enumerate((("strong", EMBER, SPLASH), ("neither", TACKLE, SPLASH), ("both", EMBER, EMBER), ("behind", TACKLE, TACKLE)))
	for j, hp in enumerate((90, 50)) for k in range(6)})

# The same with a member far stronger than it, by its move's power, type and target, and one as strong.
CASES.update({f"hwstrong-{name}-{k}": Case(TRAINER, seed(0xD4D80000, i, k), None, 5,
	{**LONG, **knows(TACKLE, HEALING_WISH), (1, HP): u16(90), (1, STATUS): u32(0), **FAST}, switch="enemy", flags=0x07, player_hp=(200, 200), foe_hp=(200, 200, 0),
	reserves=((species, (theirs,)),))
	for i, (name, species, theirs) in enumerate((("ember", 16, EMBER), ("flame", 16, 53), ("down", 16, 36), ("edge", 16, 38), ("own", 390, 53), ("even", 390, TACKLE)))
	for k in range(6)})

# The member's estimate beside its lead's: moves of its own type and of the lead's, against four moves of the lead's.
CASES.update({f"hwgrid-{own}-{species}-{theirs}-{k}": Case(TRAINER, seed(0xD4DC0000, i * 5 + j, k), None, 5,
	{**LONG, **knows(own, HEALING_WISH), (1, HP): u16(90), (1, STATUS): u32(0), **FAST}, switch="enemy", flags=0x07, player_hp=(200, 200), foe_hp=(200, 200, 0),
	reserves=((species, (theirs,)),))
	for i, own in enumerate((TACKLE, 29, 36, 38)) for j, (species, theirs) in enumerate(((16, TACKLE), (16, EMBER), (16, 36), (390, EMBER), (390, 36))) for k in range(4)})

# Flag 2's Roar with layers on the player's side (battle-moves-3.md, Roar and Whirlwind).
CASES.update({f"roar-laid-{name}-{k}": Case(TRAINER, seed(0xD4A00000, i, k), None, 4, {**LONG, **knows(ROAR, TACKLE)}, player_hp=(200, 200),
	mine=((387, (TACKLE,)), (390, (TACKLE,))), flags=0x07, hazards=((0, False, *layers),))
	for i, (name, layers) in enumerate((("none", (0,)), ("toxic", (1,)), ("spikes", (0, 1)))) for k in range(5)})

# Three layers of Spikes blown away each turn, and the foe's next on the bare side.
CASES.update({f"spun-{k}": Case(WILD, seed(0xD4E00000, 0, k), None, 3, {**LONG, **foe(191), **player_move(229), **FAST}, hazards=((0, False, 0, 3),), closing=True)
	for k in range(3)})

# Flag 2's Spikes and Toxic Spikes, beside Roar or not.
CASES.update({f"lay-flag2-{name}-{k}": Case(TRAINER, seed(0xD4F00000, i, k), None, 4, {**LONG, **knows(*moves), **player_move(SPLASH)}, mine=((390, (TACKLE,)),), flags=0x07, player_hp=(200, 200))
	for i, (name, moves) in enumerate((("plain", (TACKLE, 191)), ("roar", (TACKLE, 191, ROAR)), ("whirlwind", (TACKLE, 191, 18)), ("toxic", (TACKLE, 390, ROAR))))
	for k in range(5)})
