#!/usr/bin/env python3
"""What the battle says beside the moves (docs/design/battle-view.md, The lines of a battle): an ability as its Pokemon comes
in, what lies on a side as it hurts, a substitute hit or gone, the end of a screen, Rough Skin and Aftermath; and when.

	run.sh tools/harness/view_battle_unsaid.py ROM [off] [CASE...]

As view_battle_stages.py, whose kept menu it starts from (its `menu` command first), but a case is several turns: in each both
battlers use a move, or the player's second member comes in, with the ability the case writes into its party entry. Only what the
last turn says is printed, by frame from the choice, with each change of both HP. Interpreter. Prints numbers only."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_doubles import ABILITY, CONDITION, HP, ITEM, MAX_HP, moves, SPEED, STATUS, TYPES, u16  # noqa: E402
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS, STATES  # noqa: E402
from battle_turns import crypt, edited, ORDERS, ENTRY, PARTY, party_copies, POKEMON_BUTTON, RUN_BUTTON, SECOND_MEMBER, SHIFT_BUTTON  # noqa: E402
from view_battle_scene import FIGHT, FIRST_MOVE, MENU_SETTLES, WHAT_WILL  # noqa: E402
from view_battle_stages import log, opened, SEED, SPLASH  # noqa: E402

IN = "in"   # the player's action of a turn: the second member comes in
TACKLE, SUBSTITUTE, REFLECT, LIGHT_SCREEN, SAFEGUARD, MIST, STEALTH_ROCK, TOXIC_SPIKES = 33, 164, 115, 113, 219, 54, 446, 390
SCREEN_TURNS = 5
TAILWIND, LUCKY_CHANT, GRAVITY, SANDSTORM, WATER_GUN = 366, 381, 356, 201, 55
TURNS = {TAILWIND: 3}   # of what lasts another number of turns
ROCK, POISONED = 5, 8
FLYING, STEEL, SHADOW_TAG, ARENA_TRAP, MAGNET_PULL, LEVITATE = 2, 8, 23, 71, 42, 26
# What may keep the player's battler in as it is called back, by what is written.
RUN_AWAY = 50
WILD, WILD_MENU, RUN_WATCH = "two-wild-interp.dst", 300, 700   # a wild battle's state, the frames to its menu, and to watch after Run
KEEPS = {"shadow-tag": {(1, ABILITY): bytes([SHADOW_TAG])},
         "shadow-tag-both": {(b, ABILITY): bytes([SHADOW_TAG]) for b in (0, 1)},
         "arena-trap": {(1, ABILITY): bytes([ARENA_TRAP])},
         "arena-trap-flying": {(1, ABILITY): bytes([ARENA_TRAP]), (0, TYPES): bytes([FLYING] * 2)},
         "arena-trap-levitate": {(1, ABILITY): bytes([ARENA_TRAP]), (0, ABILITY): bytes([LEVITATE])},
         "magnet-pull": {(1, ABILITY): bytes([MAGNET_PULL])},
         "magnet-pull-steel": {(1, ABILITY): bytes([MAGNET_PULL]), (0, TYPES): bytes([STEEL] * 2)},
         "mean-look": {(0, CONDITION): (0x04000000).to_bytes(4, "little")},
         "bound": {(0, CONDITION): (0x6000).to_bytes(4, "little")}}
KEEPS["shadow-tag-run-away"] = {**KEEPS["shadow-tag"], (0, ABILITY): bytes([RUN_AWAY])}
POTION, LETTER_A = 17, 299
# Pairs begun in one turn, the player's and the foe's, that end in one, with both poisoned.
PAIRS = {"reflect-safeguard": (REFLECT, SAFEGUARD), "mist-light": (MIST, LIGHT_SCREEN), "reflect-sand": (REFLECT, SANDSTORM),
         "safeguard-mist": (SAFEGUARD, MIST), "reflects": (REFLECT, REFLECT), "chant-mist": (LUCKY_CHANT, MIST),
         "gravity-safeguard": (GRAVITY, SAFEGUARD), "gravity-chant": (GRAVITY, LUCKY_CHANT)}
BIDE, UPROAR, SPITE, FUTURE_SIGHT, ROAR, MAGNITUDE, RAIN_DANCE = 117, 253, 180, 248, 46, 222, 240
SHED_SKIN, HYDRATION, BURNED, FROZEN, ROCK_THROW = 61, 93, 0x10, 0x20, 88
# A held berry by its item, and the move that gives what it cures.
BERRIES = {"cheri": (149, 86), "chesto": (150, 147), "pecha": (151, 77), "rawst": (152, 261), "persim": (156, 109), "lum": (157, 86)}


def sides(move: int, turns: int, other: int = SPLASH) -> dict:
	"""`move` for `turns` turns, by the player and by the foe."""
	return {0: ((move, other),) * turns, 1: ((other, move),) * turns}


TURN = 2400   # frames of a turn at most
GEODUDE, EKANS, IMMUNITY, LEAF_GUARD, MAGIC_GUARD, SUNNY_DAY = 74, 23, 17, 102, 98, 241
ARRIVALS = {"pressure": 46, "mold-breaker": 104, "frisk": 119, "anticipation": 107, "forewarn": 108, "drizzle": 2, "sand": 45,
            "drought": 70, "snow": 117, "download": 88, "slow-start": 112, "trace": 36}

# Per case: the turns, each the player's and the foe's action; the newcomer's ability; what else is written at each menu.
CASES = {
	**{f"in-{name}": (((IN, TACKLE),), ability, {}) for name, ability in ARRIVALS.items()},
	**{f"kept-{name}": (((IN, SPLASH),), 0, extra) for name, extra in KEEPS.items()},
	**{f"{name}-{last}-{b}": (sides(move, last, other)[b], 0, {}) for b in (0, 1) for name, move, turns, other in (
		("magnitude", MAGNITUDE, (1,), SPLASH), ("bide", BIDE, (1, 2, 3), TACKLE), ("uproar", UPROAR, (1, 2, 3, 5), SPLASH),
		("spite", SPITE, (2,), TACKLE), ("future-sight", FUTURE_SIGHT, (1, 3), SPLASH), ("roar", ROAR, (1,), SPLASH)) for last in turns},
	**{f"berry-{name}-{b}": (sides(move, 1)[b ^ 1], 0, {(b, ITEM): u16(item)}) for b in (0, 1) for name, (item, move) in BERRIES.items()},
	# Both statuses at once under a Lum Berry, and a freeze under an Aspear Berry, there as the turn begins.
	**{f"berry-two-{b}": (((SPLASH, SPLASH),), 0, {(b, ITEM): u16(157), (b, STATUS): u16(POISONED), (b, CONDITION): u16(3)}) for b in (0, 1)},
	**{f"berry-aspear-{b}": (((SPLASH, SPLASH),), 0, {(b, ITEM): u16(153), (b, STATUS): u16(FROZEN)}) for b in (0, 1)},
	**{f"shed-{b}-{move}": (((move, SPLASH) if b else (SPLASH, move),), 0, {(b, ABILITY): bytes([SHED_SKIN]), (b, STATUS): u16(POISONED)})
	   for b in (0, 1) for move in (SPLASH, TACKLE, RAIN_DANCE, REFLECT, ROCK_THROW, WATER_GUN)},
	**{f"hydration-{b}-{status}": (((RAIN_DANCE, SPLASH),), 0, {(b, ABILITY): bytes([HYDRATION]), (b, STATUS): u16(status)})
	   for b in (0, 1) for status in (POISONED, BURNED)},
	"in-rocks": (((SPLASH, STEALTH_ROCK), (IN, SPLASH)), 0, {}),
	"in-rocks-pressure": (((SPLASH, STEALTH_ROCK), (IN, SPLASH)), 46, {}),
	"in-layer-pressure": (((SPLASH, TOXIC_SPIKES), (IN, SPLASH)), 46, {}),
	"in-rocks-layer": (((SPLASH, STEALTH_ROCK), (SPLASH, TOXIC_SPIKES), (IN, SPLASH)), 0, {}),
	"in-layer-poison": (((SPLASH, TOXIC_SPIKES), (IN, SPLASH)), 0, {}),
	"in-layers-poison": (((SPLASH, TOXIC_SPIKES), (SPLASH, TOXIC_SPIKES), (IN, SPLASH)), 0, {}),
	"in-layer-immune": (((SPLASH, TOXIC_SPIKES), (IN, SPLASH)), IMMUNITY, {}),
	"in-layer-guard": (((SPLASH, TOXIC_SPIKES), (IN, SPLASH)), MAGIC_GUARD, {}),
	"in-layer-leaf": (((SPLASH, TOXIC_SPIKES), (SPLASH, SUNNY_DAY), (IN, SPLASH)), LEAF_GUARD, {}),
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


def renamed(entry: bytes) -> bytes:
	"""A party entry whose nickname begins with another letter, so that the line shows whose name it gives."""
	pid, flags, check = struct.unpack_from("<IHH", entry)
	sections = crypt(list(struct.unpack_from("<64H", entry, 8)), check)
	sections[16 * ORDERS[(pid >> 13 & 31) % 24].index("C")] = LETTER_A
	check = sum(sections) & 0xFFFF
	return struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *crypt(sections, check)) + entry[0x88:]


def play(n, name: str, state: str) -> None:
	turns, ability, extra = CASES[name]
	n.load(STATES / state)
	first = n.read(PARTY, ENTRY)
	for at in party_copies(n):
		n.write(at + ENTRY, renamed(edited(first, EKANS if name.endswith("-poison") else GEODUDE, (SPLASH, TACKLE), ability)))
	start_values = {**{(b, f): u16(200) for b in (0, 1) for f in (HP, MAX_HP)}, (0, SPEED): u16(99), (1, SPEED): u16(9),
	                **{(b, ABILITY): bytes([0]) for b in (0, 1)}, **{(b, TYPES): bytes(2) for b in (0, 1)}}
	for (b, offset), data in start_values.items():
		n.write(BATTLERS + BATTLER_SIZE * b + offset, data)
	start = 0
	for k, (mine, theirs) in enumerate(turns):
		if k:
			n.run(MENU_SETTLES)
		start = turn(n, mine, theirs, extra if k == 0 else {})
	if name.startswith("kept-") and len(sys.argv) == 3:
		n.run(1, render=1)
		n.screenshot(Path.cwd() / ".harness" / "work" / f"{name}.png", "both")
	print("\ncase", name)
	for f, kind, what in log:
		if f >= start:
			print(f - start, kind, *([f"{what[0]:#x}", what[1]] if kind == "line" else [what]))
	sys.stdout.flush()


def draws(n) -> int:
	"""The generator's steps since the seed."""
	value, now = SEED, n.u32(BATTLE_RNG)
	for k in range(100):
		if value == now:
			return k
		value = (value * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
	return -1


def run_away(n, name: str) -> None:
	"""Run in a wild battle, the player's battler kept as KEEPS writes and slower than the foe."""
	n.load(STATES / WILD)
	n.run(WILD_MENU)
	for (b, offset), data in {(0, SPEED): u16(99), (1, SPEED): u16(9), **{(b, ABILITY): bytes([0]) for b in (0, 1)},
	                          **{(b, TYPES): bytes(2) for b in (0, 1)}, **KEEPS.get(name, {})}.items():
		n.write(BATTLERS + BATTLER_SIZE * b + offset, data)
	n.w32(BATTLE_RNG, SEED)
	log.clear()
	start = n.frame
	touch(n, RUN_BUTTON, 0)
	last = 0
	while n.frame < start + RUN_WATCH:
		n.run(1)
		if (now := draws(n)) != last:
			last = now
			log.append((n.frame, "draws", now))
	print("\ncase run", name)
	for f, kind, what in log:
		print(f - start, kind, *([f"{what[0]:#x}", what[1]] if kind == "line" else [what]))
	sys.stdout.flush()


def main() -> int:
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	n, state = opened(sys.argv[1], "off" in sys.argv[2:])
	for name in [w for w in sys.argv[2:] if w != "off"] or CASES:
		if name.startswith("run-"):
			run_away(n, name.removeprefix("run-"))
		else:
			play(n, name, state)
	return 0


if __name__ == "__main__":
	sys.exit(main())
