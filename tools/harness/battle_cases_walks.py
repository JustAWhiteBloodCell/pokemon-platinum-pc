"""battle_turns.py's cases of the rules the story walks met that the engine did not play: two-turn moves that hide nobody, Assist, Roar before its
target, a flinch asleep or confused, moves at one that hides (battle-moves.md)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (CONDITION, Case, HELD_ITEM, HP, LONG, MAX_HP, player_move, SPEED, STATUS, TRAINER, u16, u32, WILD)  # noqa: E402
from battle_cases_immune import foe, seed  # noqa: E402

SPLASH, TACKLE, GROWL = 150, 33, 45
RAZOR_WIND, SKULL_BASH, SKY_ATTACK, POWER_HERB = 13, 130, 143, 271
FAST, SLOW = {(0, SPEED): u16(100), (1, SPEED): u16(20)}, {(0, SPEED): u16(5), (1, SPEED): u16(20)}
CASES: dict[str, Case] = {}


def add(kind: str, base: int, rows: dict, seeds: int = 2, turns: int = 2, state: str = WILD, **more) -> None:
	"""name: (the player's move, the foe's, edits)"""
	CASES.update({f"{kind}-{name}-{k}": Case(state, seed(base, i, k), None, turns, {**LONG, **foe(theirs), **player_move(mine), **edits}, **more)
		for i, (name, (mine, theirs, edits)) in enumerate(rows.items()) for k in range(seeds)})


# Razor Wind, Skull Bash and Sky Attack: by each side, faster and slower, with a Power Herb.
CHARGED = (RAZOR_WIND, SKULL_BASH, SKY_ATTACK)
add("winds", 0x77000000, {
	**{f"{move}-fast": (move, TACKLE, FAST) for move in CHARGED}, **{f"{move}-slow": (move, TACKLE, SLOW) for move in CHARGED},
	**{f"{move}-foe": (SPLASH, move, {}) for move in CHARGED}, **{f"{move}-herb": (move, TACKLE, {**FAST, (0, HELD_ITEM): u16(POWER_HERB)}) for move in CHARGED}},
	seeds=4, turns=6)
CASES.update({f"winds-{move}-ai{flags:x}-{k}": Case(TRAINER, seed(0x77100000, i * 2 + j, k), None, 4, {
	**LONG, (1, 0x0C): u16(move) + u16(TACKLE), (1, 0x2C): bytes([10, 35])}, flags=flags)
	for i, move in enumerate(CHARGED) for j, flags in enumerate((0x01, 0x07)) for k in range(6)})

# Assist (274) in a single battle, by each side, with two more members, and with none; and with no move to take from them.
ASSIST, METRONOME = 274, 118
BENCH = ((387, (TACKLE, GROWL)), (390, (10, 52, 43)))
add("assist-one", 0x77200000, {"mine": (ASSIST, SPLASH, {}), "slow": (ASSIST, TACKLE, SLOW)}, seeds=6, turns=3, state=TRAINER, player_hp=(200, 200), mine=BENCH, flags=0)
add("assist-one-bare", 0x77210000, {"mine": (ASSIST, TACKLE, {})}, state=TRAINER, player_hp=(200, 200), mine=((387, (METRONOME, ASSIST)),))
add("assist-alone", 0x77220000, {"mine": (ASSIST, TACKLE, {}), "wild": (SPLASH, ASSIST, {})}, turns=3)
CASES.update({f"assist-one-foe-{k}": Case(TRAINER, seed(0x77230000, 0, k), 0, 3, {**LONG, **foe(ASSIST), **player_move(TACKLE)}, switch="enemy",
	reserves=((16, (TACKLE, GROWL)), (19, (10, 52, 43))), flags=0) for k in range(6)})
# The same with a member of the user's party fallen and replaced: its moves are not the others'.
CASES.update({f"assist-fell-foe-{k}": Case(TRAINER, seed(0x77240000, 0, k), 0, 4, {**LONG, **FAST, (1, 0x0C): u16(TACKLE) + u16(GROWL), (1, 0x2C): bytes([35, 40]),
	**player_move(TACKLE), (1, HP): u16(1)}, switch="enemy", player_hp=(200, 200), reserves=((16, (ASSIST,)), (19, (ASSIST, 43))), flags=0) for k in range(12)})
CASES.update({f"assist-fell-mine-{k}": Case(TRAINER, seed(0x77250000, 0, k), None, 4, {**LONG, **SLOW, (0, 0x0C): u16(GROWL) + u16(10), (0, 0x2C): bytes([40, 35]),
	**foe(TACKLE), (0, HP): u16(1)}, switch="faint", send_after=1000, mine=((387, (ASSIST,)), (390, (52, 43))), flags=0) for k in range(12)})

# Roar by both, so that the faster one's comes before its target has moved.
ROAR = 46
PHAZED = ((16, (TACKLE,)), (19, (TACKLE,)))
# One turn: who comes back later has its party entry's numbers.
CASES.update({f"roar-first-mine-{k}": Case(TRAINER, seed(0x77300000, 0, k), 0, 1, {(0, HP): u16(200), (0, MAX_HP): u16(200), **foe(ROAR), **player_move(ROAR, 20), **FAST},
	player_hp=(200, 200), switch="enemy", reserves=PHAZED, flags=0) for k in range(6)})
CASES.update({f"roar-first-foe-{k}": Case(TRAINER, seed(0x77300000, 1, k), 0, 1, {**LONG, **foe(ROAR), **player_move(ROAR, 20), (1, SPEED): u16(20)},
	player_hp=(200, 200), mine=((387, (TACKLE,)), (390, (TACKLE,))), flags=0) for k in range(6)})

# A flinch of one asleep or confused: Fake Out, then Headbutt, from the faster one.
FAKE_OUT, HEADBUTT = 252, 29
HAZE = {(0, CONDITION): u32(3)}
add("flinch-dazed", 0x77400000, {
	**{f"asleep{n}": (TACKLE, FAKE_OUT, {**SLOW, (0, STATUS): u32(n)}) for n in (1, 2, 3)},
	"confused": (TACKLE, FAKE_OUT, {**SLOW, **HAZE}), "both": (TACKLE, FAKE_OUT, {**SLOW, **HAZE, (0, STATUS): u32(1)}),
	"headbutt": (TACKLE, HEADBUTT, {**SLOW, (0, CONDITION): u32(5)}),
	"foe": (FAKE_OUT, TACKLE, {**FAST, (1, CONDITION): u32(3)}), "foe-asleep": (FAKE_OUT, TACKLE, {**FAST, (1, STATUS): u32(2)})}, seeds=4, turns=3)

# At one that hides: the moves with a way of their own, from a faster one and from a slower one.
DIG, FLY, SHADOW_FORCE = 91, 19, 467
ROLLOUT, ICE_BALL, SOLAR_BEAM, PURSUIT, FURY_CUTTER, U_TURN, PAYBACK, KNOCK_OFF, BRICK_BREAK, GIGA_DRAIN = 205, 301, 76, 228, 210, 369, 371, 282, 280, 202
add("hidden-from", 0x77500000, {
	f"{move}-{pace}": (move, DIG, speeds) for move in (ROLLOUT, ICE_BALL, SOLAR_BEAM, PURSUIT, FURY_CUTTER, U_TURN, PAYBACK, KNOCK_OFF, BRICK_BREAK, GIGA_DRAIN)
	for pace, speeds in (("fast", FAST), ("slow", SLOW))}, seeds=2, turns=5)
add("hidden-roll", 0x77600000, {
	"force": (ROLLOUT, SHADOW_FORCE, SLOW), "fly": (ROLLOUT, FLY, SLOW), "foe": (DIG, ROLLOUT, FAST),
	"late": (ROLLOUT, TACKLE, {**SLOW, (1, 0x0E): u16(FLY), (1, 0x2D): bytes([10])})}, seeds=4, turns=6)

# Metronome beside nothing, whose seeds are to call a move that locks its user.
add("calls", 0x77700000, {"splash": (METRONOME, SPLASH, FAST), "slow": (METRONOME, SPLASH, SLOW)}, seeds=4, turns=3)
# The sixth draw of a turn picks the move, by its remainder by 467: one that holds its user, from the seeds that call it, and the turns after.
CALLED = {
	13: (0x7780DD52, 0x77811889), 130: (0x778838D3, 0x77887E93), 143: (0x7788F7DF, 0x77893D9F), 76: (0x7784ECAF, 0x778535F2),
	19: (0x778152C1, 0x77818DF8), 91: (0x7785EDA3, 0x7785F82C), 205: (0x778CE9CB, 0x778CF454, 0x778D2F8B), 37: (0x77826648, 0x7782AC08),
	80: (0x778523B9, 0x77856979), 253: (0x77900640, 0x77904C00), 63: (0x77842DA3, 0x77847363), 117: (0x77877644, 0x7787B4FE),
	340: (0x7795635C, 0x7795A91C), 467: (0x779D6450, 0x779DAD93)}
CASES.update({f"called-{move}-{k}": Case(WILD, start, None, 4, {**LONG, **foe(SPLASH), **player_move(METRONOME), **FAST})
	for move, starts in CALLED.items() for k, start in enumerate(starts)})
CASES = {name: case if case.switch or case.state == TRAINER else case._replace(closing=True) for name, case in CASES.items()}
