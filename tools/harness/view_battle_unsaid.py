#!/usr/bin/env python3
"""What the battle says beside the moves (docs/design/battle-view.md, The lines of a battle): an ability as its Pokemon comes
in, what lies on a side as it hurts, a substitute hit or gone, the end of a screen, Rough Skin and Aftermath; and when.

	run.sh tools/harness/view_battle_unsaid.py ROM [off] [CASE...]

As view_battle_stages.py, whose kept menu it starts from (its `menu` command first), but a case is several turns: in each both
battlers use a move, or the player's second member comes in, with the ability the case writes into its party entry. Only what the
last turn says is printed, by frame from the choice, with each change of both HP. Interpreter. Prints numbers only."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_doubles import ABILITY, HP, ITEM, MAX_HP, moves, SPEED, STATUS, TYPES, u16  # noqa: E402
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS, STATES  # noqa: E402
from battle_turns import edited, ENTRY, PARTY, party_copies, POKEMON_BUTTON, SECOND_MEMBER, SHIFT_BUTTON  # noqa: E402
from view_battle_scene import FIGHT, FIRST_MOVE, MENU_SETTLES, WHAT_WILL  # noqa: E402
from view_battle_stages import log, opened, SEED, SPLASH  # noqa: E402

IN = "in"   # the player's action of a turn: the second member comes in
TACKLE, SUBSTITUTE, REFLECT, LIGHT_SCREEN, SAFEGUARD, MIST, STEALTH_ROCK, TOXIC_SPIKES = 33, 164, 115, 113, 219, 54, 446, 390
SCREEN_TURNS = 5
TAILWIND, LUCKY_CHANT, GRAVITY, SANDSTORM, WATER_GUN = 366, 381, 356, 201, 55
TURNS = {TAILWIND: 3}   # of what lasts another number of turns
ROCK, POISONED = 5, 8
POTION = 17
# Pairs begun in one turn, the player's and the foe's, that end in one, with both poisoned.
PAIRS = {"reflect-safeguard": (REFLECT, SAFEGUARD), "mist-light": (MIST, LIGHT_SCREEN), "reflect-sand": (REFLECT, SANDSTORM),
         "safeguard-mist": (SAFEGUARD, MIST), "reflects": (REFLECT, REFLECT), "chant-mist": (LUCKY_CHANT, MIST),
         "gravity-safeguard": (GRAVITY, SAFEGUARD), "gravity-chant": (GRAVITY, LUCKY_CHANT)}
TURN = 2400   # frames of a turn at most
GEODUDE = 74
ARRIVALS = {"pressure": 46, "mold-breaker": 104, "frisk": 119, "anticipation": 107, "forewarn": 108, "drizzle": 2, "sand": 45,
            "drought": 70, "snow": 117, "download": 88, "slow-start": 112, "trace": 36}

# Per case: the turns, each the player's and the foe's action; the newcomer's ability; what else is written at each menu.
CASES = {
	**{f"in-{name}": (((IN, TACKLE),), ability, {}) for name, ability in ARRIVALS.items()},
	"in-rocks": (((SPLASH, STEALTH_ROCK), (IN, SPLASH)), 0, {}),
	"in-rocks-pressure": (((SPLASH, STEALTH_ROCK), (IN, SPLASH)), 46, {}),
	"in-layer-pressure": (((SPLASH, TOXIC_SPIKES), (IN, SPLASH)), 46, {}),
	"in-rocks-layer": (((SPLASH, STEALTH_ROCK), (SPLASH, TOXIC_SPIKES), (IN, SPLASH)), 0, {}),
	"in-frisk-item": (((IN, SPLASH),), 119, {(1, ITEM): u16(POTION)}),
	"in-anticipation-strong": (((IN, WATER_GUN),), 107, {}),
	"in-layer": (((SPLASH, TOXIC_SPIKES), (IN, SPLASH)), 0, {}),
	"in-layers": (((SPLASH, TOXIC_SPIKES), (SPLASH, TOXIC_SPIKES), (IN, SPLASH)), 0, {}),
	**{f"{name}-{b}": (((TACKLE, SPLASH) if b == 0 else (SPLASH, TACKLE),), 0, {(b ^ 1, ABILITY): bytes([ability]), **extra(b ^ 1)})
	   for b in (0, 1) for name, ability, extra in (
		("rough-skin", 24, lambda t: {}), ("aftermath", 106, lambda t: {(t, HP): u16(1)}))},
	**{f"substitute-{name}-{b}": (((SUBSTITUTE, SPLASH), (SPLASH, TACKLE)) if b == 0 else ((SPLASH, SUBSTITUTE), (TACKLE, SPLASH)), 0,
	                              {(b, MAX_HP): u16(size)})
	   for b in (0, 1) for name, size in (("hit", 200), ("gone", 16))},
	**{f"ends-{move}-{b}": (((move, SPLASH) if b == 0 else (SPLASH, move), *[(SPLASH, SPLASH)] * (TURNS.get(move, SCREEN_TURNS) - 1)), 0, {})
	   for b in (0, 1) for move in (REFLECT, LIGHT_SCREEN, SAFEGUARD, MIST, TAILWIND, LUCKY_CHANT, GRAVITY)},
	**{f"both-{name}": ((pair, *[(SPLASH, SPLASH)] * (SCREEN_TURNS - 1)), 0, {(b, STATUS): u16(POISONED) for b in (0, 1)})
	   for name, pair in PAIRS.items()},
	**{f"substitute-strong-{b}": (((SUBSTITUTE, SPLASH), (SPLASH, WATER_GUN)) if b == 0 else ((SPLASH, SUBSTITUTE), (WATER_GUN, SPLASH)), 0,
	                              {(b, TYPES): bytes([ROCK] * 2), (b, MAX_HP): u16(400)}) for b in (0, 1)},
}


def touch(n, at: tuple, wait: int) -> None:
	n.touch(*at)
	n.run(6)
	n.touch(None)
	n.run(wait)


def turn(n, mine, theirs: int, extra: dict) -> int:
	"""Plays one turn from the menu to the next menu, or TURN frames; returns the frame of the choice."""
	known = {**moves(1, *[theirs] * 4), **({} if mine == IN else moves(0, *[mine] * 4))}
	for (b, offset), data in {**known, **extra}.items():
		n.write(BATTLERS + BATTLER_SIZE * b + offset, data)
	n.w32(BATTLE_RNG, SEED)
	log.clear()
	if mine == IN:
		touch(n, POKEMON_BUTTON, 70)
		touch(n, SECOND_MEMBER, 70)
		start = n.frame
		touch(n, SHIFT_BUTTON, 0)
	else:
		touch(n, FIGHT, 40)
		start = n.frame
		touch(n, FIRST_MOVE, 0)
	hp = lambda: tuple(n.u16(BATTLERS + BATTLER_SIZE * b + HP) for b in (0, 1))  # noqa: E731
	last = hp()
	while n.frame < start + TURN:
		n.run(1)
		if (now := hp()) != last:
			last = now
			log.append((n.frame, "hp", f"{now[0]} {now[1]}"))
		if any(kind == "line" and what[1] == WHAT_WILL and f > start + 60 for f, kind, what in log):
			break
	return start


def play(n, name: str, state: str) -> None:
	turns, ability, extra = CASES[name]
	n.load(STATES / state)
	first = n.read(PARTY, ENTRY)
	for at in party_copies(n):
		n.write(at + ENTRY, edited(first, GEODUDE, (SPLASH, TACKLE), ability))
	start_values = {**{(b, f): u16(200) for b in (0, 1) for f in (HP, MAX_HP)}, (0, SPEED): u16(99), (1, SPEED): u16(9),
	                **{(b, ABILITY): bytes([0]) for b in (0, 1)}, **{(b, TYPES): bytes(2) for b in (0, 1)}}
	for (b, offset), data in start_values.items():
		n.write(BATTLERS + BATTLER_SIZE * b + offset, data)
	start = 0
	for k, (mine, theirs) in enumerate(turns):
		if k:
			n.run(MENU_SETTLES)
		start = turn(n, mine, theirs, extra if k == 0 else {})
	print("\ncase", name)
	for f, kind, what in log:
		if f >= start:
			print(f - start, kind, *([f"{what[0]:#x}", what[1]] if kind == "line" else [what]))
	sys.stdout.flush()


def main() -> int:
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	n, state = opened(sys.argv[1], "off" in sys.argv[2:])
	for name in [w for w in sys.argv[2:] if w != "off"] or CASES:
		play(n, name, state)
	return 0


if __name__ == "__main__":
	sys.exit(main())
