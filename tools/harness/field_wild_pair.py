#!/usr/bin/env python3
"""A wild battle met on the grass while a companion walks with the player (docs/re/encounters.md, Beside a companion).

	field_wild_pair.py meet ROM [--trials N]   who comes, and the field's draws for them
	field_wild_pair.py state ROM               wild-pair-interp.dst, LEAD frames before the first choice, 30 of each ball in the bag
	field_wild_pair.py opening ROM             the lines, cries and sounds from the battle's first picture to the menu
	field_wild_pair.py play ROM ACT...         from that state, each ACT: fight, run, ball, ball1 (one foe down first); run-A-B-C-D: run with the battlers at these
	                                           speeds

Each trial meets a battle as battle_wild.py does (grass-jit.dst, a quiet seed for the step's own draws, then a seed that
passes both rate checks), with flag 0x961 set and variable 0x403F at 608, Eterna Forest's companion, and once more with
the flag clear. Printed: the field's draws from the encounter code's first to the battle's seed, as return addresses
with a count, and the four battlers' species, level, HP and moves once the battle asks for its first choice. `play`
prints the battle's draws as battle_doubles.py records them (return address, attacker, target), the battlers after
them, and whether the field is back; with PT_PAIR_PICTURES=DIR (in .harness/) it keeps both screens after the act.
Prints numbers only. About ten seconds a trial. Run through tools/harness/run.sh."""
import argparse
import itertools
import os
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_doubles import (ATTACKER, CONTEXT, FIGHT_BUTTON, FIRST_CHOICE, FIRST_MOVE, LEAD, MAGNEMITE_BOX,  # noqa: E402
                            PASS_CALLS, TARGET)
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, STATES, battler, step, tile  # noqa: E402
from battle_turns import BAG_BALLS, BAG_BUTTON, BALL_AT, BALL_POCKET, HP, MAX_HP, RUN_BUTTON, USE_BUTTON  # noqa: E402
from battle_wild import FIELD, QUIET, SEED_LR, STEPS, battle_starts  # noqa: E402
from nds import Nds, lcg_draws  # noqa: E402
from script_commands import flag, variable  # noqa: E402
from view_battle_cry import STARTS_CRY  # noqa: E402
from view_battle_lines import FETCH, MENU as MENU_LINE  # noqa: E402
from view_battle_opening import OPENING, SOUNDS  # noqa: E402

COMPANION, WHO, CHERYL = 0x961, 0x403F, 608
ASKED = 1500                # frames within which the battle opens and chooses
STATE = STATES / "wild-pair-interp.dst"
MENU, SETTLED = 420, 1100    # frames from the choice until the menu takes a touch, and with no draw until an act is over
SPEED, SEED = 0x06, 0x5A17C3D1


def trial(n: Nds, seed: int, beside: bool, stop: int | None = None, watch: bool = False) -> int | None:
	"""The frames from the step to the first choice; with `stop`, ends that many frames after the step."""
	n.load(STATES / "grass-jit.dst")
	at, bit = flag(COMPANION)
	n.write(at, bytes([n.u8(at) | bit if beside else n.u8(at) & ~bit & 0xFF]))
	n.w16(variable(WHO), CHERYL if beside else 0)
	n.write(BAG_BALLS, b"".join(v.to_bytes(2, "little") for ball in (4, 3, 2, 1) for v in (ball, 30)))
	step(n)
	n.write(STEPS, bytes([5]))
	draws, seeded, chosen = [], [], []

	def drawn(a: int, s: int) -> None:
		if not seeded:
			draws.append(n.register("r14"))

	def battles(a: int, s: int) -> None:
		lr = n.register("r14")
		if lr == SEED_LR and not seeded:
			seeded.append(n.u32(BATTLE_RNG))
		elif lr == FIRST_CHOICE and not chosen:
			chosen.append(n.frame)

	seen: list[tuple[int, str, int]] = []
	if watch:
		see = lambda what, read: lambda _a, _s: seen.append((n.frame, what, read()))  # noqa: E731
		n.hook("exec", FETCH, see("line", lambda: n.register("r1")))
		n.hook("exec", STARTS_CRY, see("cry", lambda: n.register("r1")))
		for address in SOUNDS:
			n.hook("exec", address, see("sound", lambda: n.register("r0")))
		for address in OPENING:
			n.hook("exec", address, see("opening", lambda: 0))
	n.pin_rng(QUIET)
	n.hold("right")
	x = tile(n)[0]
	for _ in range(30):
		n.run(1)
		if lcg_draws(QUIET, n.u32(FIELD), 10) == 3:
			break
	n.pin_rng(seed)
	n.hook("write", FIELD, drawn, size=4)
	n.hook("write", BATTLE_RNG, battles, size=4)
	for _ in range(40):
		n.run(1)
		if tile(n)[0] != x:
			break
	n.hold()
	began = n.frame
	while not chosen and n.frame - began < (ASKED if stop is None else stop):
		n.run(1)
	n.hook("write", FIELD, None, size=4)
	n.hook("write", BATTLE_RNG, None, size=4)
	if stop is not None:
		return None
	if watch:
		while n.frame - began < 2 * ASKED and not any(w == "line" and x == MENU_LINE for _, w, x in seen):
			n.run(1)
		for address in (FETCH, STARTS_CRY, *SOUNDS, *OPENING):
			n.hook("exec", address, None)
		start = next((f for f, w, _ in seen if w == "opening"), None)
		if start is None:
			print("no opening")
			return None
		for f, w, x in dict.fromkeys(seen):
			if f >= start and w != "opening":
				print(f"  {f - start:5} {w} {x if w != 'sound' else hex(x)}")
		return None
	print(f"seed {seed:08x} companion {int(beside)}: battle seed {seeded[0]:08x}" if seeded else f"seed {seed:08x}: no battle",
	      f"first choice {chosen[0] - began if chosen else None}")
	print("  field draws", len(draws), " ".join(f"{lr:08x}x{len(list(g))}" for lr, g in itertools.groupby(draws)))
	standing(n)
	return chosen[0] - began if chosen else None


def standing(n: Nds) -> None:
	for i in range(4):
		b = battler(n, i)
		print(f"  battler {i}: {b['species']} level {b['level']} hp {b['hp']}/{b['max_hp']} moves {b['moves']} pp {b['pp']}")
	sys.stdout.flush()


def play(n: Nds, act: str) -> None:
	n.load(STATE)
	speeds = [int(v) for v in act.split("-")[1:]]   # run-A-B-C-D
	for b, speed in enumerate(speeds):
		n.w16(BATTLERS + b * BATTLER_SIZE + SPEED, speed)
	if act == "run1":   # battler 1 down, the faster of the two; then the player's run at a speed between theirs
		n.w16(BATTLERS + BATTLER_SIZE + HP, 1)
		for at in (HP, MAX_HP):   # the companion does not end the battle first
			n.w16(BATTLERS + 3 * BATTLER_SIZE + at, 999)
		for b, speed in enumerate((200, 150, 1, 9)):
			n.w16(BATTLERS + b * BATTLER_SIZE + SPEED, speed)
	if act == "ball1":
		n.w16(BATTLERS + 3 * BATTLER_SIZE + HP, 1)
		for at in (HP, MAX_HP):
			n.w16(BATTLERS + BATTLER_SIZE + at, 999)
		n.w16(BATTLERS + SPEED, 200)
	n.w32(BATTLE_RNG, SEED)
	draws, last = [], [n.frame]

	def drawn(a: int, s: int) -> None:
		lr = n.register("r14")
		if lr == FIRST_CHOICE and draws and not draws[-1].startswith(f"{FIRST_CHOICE:08x}"):
			draws.append("|")
		draws.append(f"{lr:08x}:{n.read(CONTEXT + ATTACKER, 1)[0]}:{n.read(CONTEXT + TARGET, 1)[0]}")
		last[0] = n.frame

	lines: list[tuple[int, int]] = []
	n.hook("exec", FETCH, lambda a, s: lines.append((n.frame, n.register("r1"))))
	n.hook("write", BATTLE_RNG, drawn, size=4)
	for call in PASS_CALLS:
		n.hook("exec", call, lambda a, s: draws.append(f"call:{a:08x}"))

	def touches(*points) -> None:
		for p in points:
			n.touch(*p)
			n.run(4)
			n.touch(None)
			n.run(90)

	def settle() -> None:
		while n.frame - last[0] < SETTLED and tile(n) == (0, 0):
			n.run(10)

	pictures = os.environ.get("PT_PAIR_PICTURES")

	def shots(k: str) -> None:
		if pictures:
			n.run(6, render=6)   # a picture is only what the last frames drew
		for screen in ("top", "bottom") if pictures else ():
			n.screenshot(f"{pictures}/pair-{act}-{k}-{screen}.png", screen)

	n.run(MENU)
	if act in ("fight", "ball1", "run1"):
		touches(FIGHT_BUTTON, FIRST_MOVE, (60, 45) if act == "ball1" else MAGNEMITE_BOX)
		settle()
		print(f"{act}: after the first turn")
		standing(n)
		shots("menu")
	if act.startswith("ball"):
		for k, spot in enumerate((BAG_BUTTON, BALL_POCKET, BALL_AT[4], USE_BUTTON)):
			touches(spot)
			shots(f"bag{k}")
	elif act.startswith("run"):
		if act == "run1":
			n.w16(BATTLERS + SPEED, 50)
		touches(RUN_BUTTON)
	last[0] = n.frame
	for k in range(4 if pictures else 0):
		shots(str(k))
		n.run(60)
	settle()
	print(f"{act}: field back {tile(n) != (0, 0)}, draws {' '.join(draws)}")
	print(f"  lines {' '.join(f'{f - lines[0][0]}:{x}' for f, x in dict.fromkeys(lines))}")
	n.hook("exec", FETCH, None)
	standing(n)
	n.hook("write", BATTLE_RNG, None)
	for call in PASS_CALLS:
		n.hook("exec", call, None)


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("command", choices=["meet", "state", "opening", "play"])
	ap.add_argument("rom")
	ap.add_argument("acts", nargs="*", metavar="ACT")
	ap.add_argument("--trials", type=int, default=3)
	a = ap.parse_args()
	rnd = random.Random(5)
	seeds = list(itertools.islice((s for s in iter(lambda: rnd.getrandbits(32), None) if battle_starts(s)), a.trials))
	n = Nds(a.rom, jit=False)
	if a.command == "play":
		for act in a.acts:
			play(n, act)
	elif a.command == "state":
		asked = trial(n, seeds[0], True)
		if asked is None:
			sys.exit("field_wild_pair: the battle did not ask for a choice")
		trial(n, seeds[0], True, stop=asked - LEAD)
		n.save(STATE)
	elif a.command == "opening":
		for seed in seeds:
			trial(n, seed, True, watch=True)
	else:
		for seed in seeds:
			trial(n, seed, True)
			trial(n, seed, False)
	n.close()
	return 0


if __name__ == "__main__":
	sys.exit(main())
