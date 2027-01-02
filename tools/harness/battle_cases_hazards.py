"""battle_turns.py's cases of a Pokémon that comes in onto Stealth Rock, Toxic Spikes or Spikes in a single battle, in each way
(battle-moves-3.md, Stealth Rock; Toxic Spikes)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_case import (Case, HP, LEVEL, LEVITATE, LONG, MUD_SLAP, PAIR, player_move, SPEED,  # noqa: E402
                         TRAINER, TYPES, u16)

CASES: dict[str, Case] = {}

TACKLE, BATON, UTURN, ROARS = 33, 226, 369, 46
MAGIC_GUARD, IMMUNITY = 98, 17
ROCKS, ONE, TWO_LAYERS, ALL = (True, 0), (False, 1), (False, 2), (True, 2)   # rocks, and Toxic Spikes' layers
# Who comes in onto what: the species and, where the case sets one, the ability.
COMERS = {
	"rocks": (ROCKS, 387), "rocks-weak": (ROCKS, 390), "rocks-weaker": (ROCKS, 6), "rocks-strong": (ROCKS, 27),
	"rocks-stronger": (ROCKS, 448), "rocks-guard": (ROCKS, 387, MAGIC_GUARD),
	"one": (ONE, 390), "two": (TWO_LAYERS, 390), "one-poison": (ONE, 23), "two-poison": (TWO_LAYERS, 23),
	"one-steel": (ONE, 81), "one-flies": (ONE, 396), "one-floats": (ONE, 390, LEVITATE), "one-immune": (ONE, 390, IMMUNITY),
	"one-guard": (ONE, 390, MAGIC_GUARD), "all": (ALL, 390),
	**{f"spikes{n}": ((False, 0, n), 390) for n in (1, 2, 3)}, "spikes-flies": ((False, 0, 3), 396), "spikes-floats": ((False, 0, 3), 390, LEVITATE),
	"spikes-guard": ((False, 0, 3), 390, MAGIC_GUARD), "spikes-steel": ((False, 0, 2), 81), "spikes-all": ((True, 1, 2), 390),
	"spikes-poison": ((True, 2, 1), 23),
}


def laid(side: int, what: tuple) -> tuple:
	return ((side, *what),)


def comer(name: str) -> tuple:
	(what, species, *ability) = COMERS[name]
	return what, ((species, (TACKLE,), *ability),)


def seed(base: int, i: int, k: int) -> int:
	return (base + 0x3D4C5B7 * k + 0x51F2B3 * i) & 0xFFFFFFFF


SHORT = ("rocks", "one", "spikes1")
# The player's switch by choice, at a foe with Tackle alone.
CASES.update({f"hazard-switch-{name}-{k}": Case(
	PAIR, seed(0xCA000000, i, k), None, 3, {**LONG, (1, 0x0C): u16(TACKLE) + u16(0) * 3}, switch="turn1", flags=1,
	player_hp=(200, 200), mine=comer(name)[1], hazards=laid(0, comer(name)[0]))
	for i, name in enumerate(COMERS) for k in range(2)})
# After a faint: the player's, and the trainer's next.
CASES.update({f"hazard-faint-{name}-{k}": Case(
	TRAINER, seed(0xCB000000, i, k), None, 3, {**LONG, (0, HP): u16(1), (0, SPEED): u16(1)}, switch="faint", flags=1,
	player_hp=(200, 200), mine=comer(name)[1], hazards=laid(0, comer(name)[0]), send_after=2400)
	for i, name in enumerate(("rocks", "one", "one-poison", "all", "spikes3", "spikes-all")) for k in range(2)})
CASES.update({f"hazard-next-{name}-{k}": Case(
	TRAINER, seed(0xCB800000, i, k), None, 3, {**LONG, (1, HP): u16(1), (1, LEVEL): bytes([2]), (0, SPEED): u16(200)},
	switch="enemy", flags=1, player_hp=(200, 200), reserves=comer(name)[1], hazards=laid(1, comer(name)[0]))
	for i, name in enumerate(("rocks", "one", "one-poison", "all", "spikes3", "spikes-all")) for k in range(2)})
# The player's free switch before the trainer's next.
CASES.update({f"hazard-free-{name}-{k}": Case(
	PAIR, seed(0xCBC00000, i, k), None, 3, {**LONG, (1, HP): u16(1), (1, LEVEL): bytes([2]), (0, SPEED): u16(200)},
	switch="free", flags=1, player_hp=(200, 200), mine=comer(name)[1] if what else ((390, (TACKLE,)),), reserves=((387, (TACKLE,)),),
	hazards=laid(0, comer(name)[0]) if what else ())
	for i, (name, what) in enumerate((("none", False), ("rocks", True), ("one", True), ("all", True), ("spikes3", True))) for k in range(2)})
# The trainer's switch out (battle_cases_turns.py, tieswitch).
CASES.update({f"hazard-out-{name}-{k}": Case(
	TRAINER, seed(0xCC000000, i, k), None, 6,
	{**LONG, **player_move(MUD_SLAP, 10), (1, 0x0C): u16(TACKLE), (1, LEVEL): bytes([2]), (0, SPEED): u16(100), (1, SPEED): u16(100)},
	switch="enemy", reserves=((19, (52,), LEVITATE),), hazards=laid(1, what))
	for i, (name, what) in enumerate({"rocks": ROCKS, "one": ONE, "spikes1": (False, 0, 1)}.items()) for k in range(2)})
# Baton Pass, U-turn and Roar, on each side.
CASES.update({f"hazard-{way}-{name}-{k}": Case(
	TRAINER, seed(0xCC800000, i * 4 + j, k), None, 3, {**LONG, **player_move(move, 20), (1, 0x0C): u16(TACKLE) + u16(0) * 3},
	switch="baton", flags=1, player_hp=(200, 200), mine=comer(name)[1], hazards=laid(0, comer(name)[0]))
	for i, (way, move) in enumerate({"baton": BATON, "uturn": UTURN}.items()) for j, name in enumerate(SHORT) for k in range(2)})
# Two turns at the foe's, and one with Roar at the foe: who comes back later has its party entry's HP, which the case does not set.
CASES.update({f"hazard-{way}-foe-{name}-{k}": Case(
	TRAINER, seed(0xCD000000, i * 4 + j, k), 0, 2,
	{**LONG, (1, 0x0C): u16(move) + u16(TACKLE) + u16(0) * 2, (1, 0x2C): bytes([20, 30])},
	switch="enemy", flags=0, player_hp=(200, 200), reserves=(*comer(name)[1], (19, (TACKLE,))), hazards=laid(1, comer(name)[0]))
	for i, (way, move) in enumerate({"baton": BATON, "uturn": UTURN}.items()) for j, name in enumerate(SHORT) for k in range(2)})
CASES.update({f"hazard-roar-{name}-{k}": Case(
	TRAINER, seed(0xCD800000, j, k), None, 1, {**LONG, **player_move(ROARS, 20)}, switch="enemy", flags=1, player_hp=(200, 200),
	reserves=(*comer(name)[1], (19, (TACKLE,))), hazards=laid(1, comer(name)[0]))
	for j, name in enumerate(SHORT) for k in range(2)})
CASES.update({f"hazard-roar-mine-{name}-{k}": Case(
	TRAINER, seed(0xCE000000, j, k), 0, 3, {**LONG, (1, 0x0C): u16(ROARS), (1, 0x2C): bytes([20])}, flags=0, player_hp=(200, 200),
	mine=(*comer(name)[1], (387, (TACKLE,))), hazards=laid(0, comer(name)[0]))
	for j, name in enumerate(SHORT) for k in range(2)})

# Who comes in falls to the rocks, and for the player's switch the one that left is sent in again: at 26 of 200 HP a Fire type falls to them and the Grass type sent in after it stays, but not at 25.
SECOND, THIRD = (190, 40), (64, 88)   # where the party screen has the two behind the one that is out
BURNT = (390, (TACKLE,))
WHOLE = (387, (TACKLE,))
CASES.update({f"fallen-switch-{name}-{k}": Case(
	PAIR, seed(0xCF000000, i, k), None, 3, {**LONG, (0, HP): u16(26), (1, 0x0C): u16(move) + u16(0) * 3, (0, SPEED): u16(speed), (1, SPEED): u16(80)},
	switch="turn1", flags=1, player_hp=(26, 200), mine=(BURNT, WHOLE), hazards=laid(0, ROCKS), send_after=1600, then=SECOND)
	for i, (name, move, speed) in enumerate((("splash", 150, 50), ("tackle", TACKLE, 50), ("quick", TACKLE, 200), ("toxic", 92, 50)))
	for k in range(3)})
CASES.update({f"fallen-faint-{k}": Case(
	TRAINER, seed(0xCF800000, 0, k), 0, 1, {**LONG, (0, HP): u16(1), (0, SPEED): u16(1)}, switch="faint", flags=1,
	player_hp=(26, 200), mine=(BURNT, WHOLE), hazards=laid(0, ROCKS), send_after=2400, then=THIRD) for k in range(1, 4)})
# The trainer's: its next after a faint, and the one it switches to, a Ghost untouched by its two Normal moves (battle.md, test c).
BITE, SCRATCH = 44, 10
CASES.update({f"fallen-next-{k}": Case(
	TRAINER, seed(0xD0800000, 0, k), None, 1, {**LONG, (1, HP): u16(1), (1, LEVEL): bytes([2]), (0, SPEED): u16(200)},
	switch="enemy", flags=1, player_hp=(200, 200), foe_hp=(26, 200), reserves=(BURNT, WHOLE), hazards=laid(1, ROCKS), then=())
	for k in range(4)})
CASES.update({f"fallen-out-{k}": Case(
	TRAINER, seed(0xD1800000, 0, k), None, 1,
	{**LONG, (1, HP): u16(26), (0, TYPES): bytes([7, 7]), (1, 0x0C): u16(TACKLE) + u16(SCRATCH) + u16(0) * 2, (1, 0x2C): bytes([30, 30, 0, 0])},
	switch="enemy", flags=1, player_hp=(200, 200), foe_hp=(26, 200), reserves=((390, (BITE,)), WHOLE), hazards=laid(1, ROCKS), then=())
	for k in range(4)})
# Who comes in falls to Spikes alone: 25 of 25 HP left, and one that flies stays after it.
FLIES, LAID = (396, (TACKLE,)), (False, 0, 1)
CASES.update({f"fallen-spikes-switch-{name}-{k}": Case(
	PAIR, seed(0xD2000000, i, k), None, 3, {**LONG, (0, HP): u16(25), (1, 0x0C): u16(move) + u16(0) * 3, (0, SPEED): u16(50), (1, SPEED): u16(80)},
	switch="turn1", flags=1, player_hp=(25, 200), mine=(BURNT, FLIES), hazards=laid(0, LAID), send_after=1600, then=SECOND)
	for i, (name, move) in enumerate((("splash", 150), ("tackle", TACKLE))) for k in range(2)})
CASES.update({f"fallen-spikes-next-{k}": Case(
	TRAINER, seed(0xD2800000, 0, k), None, 1, {**LONG, (1, HP): u16(1), (1, LEVEL): bytes([2]), (0, SPEED): u16(200)},
	switch="enemy", flags=1, player_hp=(200, 200), foe_hp=(25, 200), reserves=(BURNT, FLIES), hazards=laid(1, LAID), then=())
	for k in range(3)})
