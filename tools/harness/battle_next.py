#!/usr/bin/env python3
"""Which of a trainer's Pokémon the game sends in after its first faints (docs/re/battle.md, The trainer's next
Pokémon), checked case by case.

	python3 battle_next.py ROM          run every case below, several at once, each through run.sh; print ok or FAIL
	run.sh battle_next.py ROM CASE      run one case and print the species sent in

Each case starts from ai-trainer-interp.dst (battle_ai.py) with the trainer's party edited: after its first member,
copies of that member with other species and moves (battle_turns.edited), the count set to match. The first member is
put at level 2 and 1 HP, and the player's Turtwig at 200 HP, so the player knocks it out on the first turn. A case may
write the player's battler's types first. A is pressed 6 frames in every 60; the species of battler 1 is read when it
changes. Interpreter; about a minute a case. Prints numbers only."""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, STATES  # noqa: E402
from battle_turns import ENTRY, HP, LEVEL, MAX_HP, TRAINER, TRAINER_PARTIES, edited, u16  # noqa: E402
from nds import Nds, jobs  # noqa: E402

TYPES = 0x24
GRASS, WATER, GROUND, FIGHTING, POISON, BUG, ICE = 12, 11, 4, 1, 3, 6, 15
# Name: (reserves as (species, moves), the player's types or None for Turtwig's grass, the species expected).
CASES = {
	"order": (((1, (10, 43)), (4, (10, 43))), None, 1),           # no super-effective move, equal damage: the earlier
	"order-swapped": (((4, (10, 43)), (1, (10, 43))), None, 4),
	"ember": (((1, (10, 43)), (4, (52, 43))), None, 4),            # Charmander's score and Ember
	"ember-first": (((4, (52, 43)), (1, (10, 43))), None, 4),
	"both-ember": (((1, (52, 43)), (4, (52, 43))), None, 4),       # the higher score of two with Ember
	"only-bulbasaur-ember": (((1, (52, 43)), (4, (10, 43))), None, 1),  # Charmander struck out
	"mega-punch": (((1, (33,)), (4, (34,))), None, 4),             # phase 2: Body Slam over Tackle
	"mega-punch-first": (((1, (34,)), (4, (33,))), None, 1),
	"status-only": (((1, (43, 45)), (4, (39,))), None, 1),         # no damage at all: the first
	"three": (((1, (10, 43)), (4, (33,)), (7, (34,))), None, 7),
	"tie-80": (((19, (55,)), (170, (55,))), (GROUND, GROUND), 19),  # a single-typed opponent counts once
	"tie-80-swapped": (((170, (55,)), (19, (55,))), (GROUND, GROUND), 170),
	"sunny-day": (((19, (33,)), (4, (241,))), None, 4),            # a status move counts by its type
	"mixed": (((19, (34,)), (1, (52,))), (GRASS, WATER), 19),      # ×2 and ×0.5 is not super effective
	"no-stab": (((19, (33,)), (1, (1,))), None, 1),                # Pound over Tackle with its bonus
	"no-stab-swapped": (((1, (1,)), (19, (33,))), None, 1),
	# The score is kept in a byte: 320 (Kadabra, Charmander, Magcargo) reads 64, below Rattata's 80 and above
	# Bulbasaur's 60; Charizard's 240 fits.
	"byte": (((64, (60,)), (19, (64,))), (FIGHTING, POISON), 19),
	"byte-swapped": (((19, (64,)), (64, (60,))), (FIGHTING, POISON), 19),
	"byte-not": (((64, (60,)), (19, (64,))), (FIGHTING, FIGHTING), 64),
	"byte-fire": (((4, (52,)), (19, (52,))), (GRASS, BUG), 19),
	"byte-two": (((219, (52,)), (19, (52,))), (ICE, BUG), 19),
	"byte-under": (((6, (52,)), (19, (52,))), (ICE, BUG), 6),
	"byte-64": (((1, (52,)), (219, (52,))), (ICE, BUG), 219),
}


def sent_in(rom: str, name: str) -> None:
	"""Prints the species sent in, or none; the emulator's close ends the process, so this prints first."""
	reserves, types, _ = CASES[name]
	n = Nds(rom, jit=False)
	n.load(STATES / TRAINER)
	first = n.read(TRAINER_PARTIES[0], ENTRY)
	for a in TRAINER_PARTIES:
		for k, (species, moves) in enumerate(reserves, 1):
			n.write(a + ENTRY * k, edited(first, species, moves))
		n.w32(a - 4, 1 + len(reserves))
	n.write(BATTLERS + BATTLER_SIZE + HP, u16(1))
	n.write(BATTLERS + BATTLER_SIZE + LEVEL, bytes([2]))
	for f in (HP, MAX_HP):
		n.write(BATTLERS + f, u16(200))
	if types:
		n.write(BATTLERS + TYPES, bytes(types))
	n.w32(BATTLE_RNG, 0x12345678)
	was = n.u16(BATTLERS + BATTLER_SIZE)
	for f in range(2400):
		n.hold(*(("a",) if f % 60 < 6 else ()))
		n.run(1)
		species = n.u16(BATTLERS + BATTLER_SIZE)
		if species != was:
			break
	else:
		species = None
	print(species if species is not None else "none", flush=True)
	n.close()


def main() -> int:
	rom = sys.argv[1]
	if len(sys.argv) > 2:
		sent_in(rom, sys.argv[2])
		return 0
	runs, failed = {}, 0
	queue = list(CASES)
	here = Path(__file__).resolve()
	while queue or runs:
		while queue and len(runs) < jobs():
			name = queue.pop(0)
			runs[name] = subprocess.Popen([str(here.parent / "run.sh"), str(here), rom, name], stdout=subprocess.PIPE,
			                              stderr=subprocess.DEVNULL, text=True)
		name = next(iter(runs))
		out, _ = runs.pop(name).communicate()
		# The emulator prints to stdout as well: the answer is the line that is a number or "none".
		got = next((w for w in out.split() if w.isdigit() or w == "none"), "none")
		ok = got == str(CASES[name][2])
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: sent in {got}, expected {CASES[name][2]}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
