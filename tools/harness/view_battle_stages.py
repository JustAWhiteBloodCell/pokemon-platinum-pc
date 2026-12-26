#!/usr/bin/env python3
"""What the battle says of a stat stage that rises, falls or stays (docs/design/battle-view.md, Stat changes), and when.

	run.sh tools/harness/view_battle_stages.py ROM menu [off]
	run.sh tools/harness/view_battle_stages.py ROM [off] [CASE...]

From two-wild-interp.dst, command 229 starts a battle with trainer 195; `menu` keeps the state at its first command menu, and
each case starts from that, the generator pinned; with
`off` the battle scene is OFF. Both battlers have 200 HP; the one that acts knows the case's move alone, in each slot,
and the other Splash, the player first. Prints, by frame from the choice, each entry fetched (0x0200B1EC: bank handle,
entry), each sequence started (0x02005748) and each change of the 16 stage bytes. Interpreter. Prints numbers only."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_doubles import ABILITY, HP, MAX_HP, moves, SPEED, u16  # noqa: E402
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS, STATES  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import patched, words  # noqa: E402
from view_battle_scene import (BLOCK0, FIGHT, FIRST_MOVE, MENU_SETTLES, MESSAGE_FETCH, OPTIONS, PARTY_BYTES,  # noqa: E402
                               PARTY_SECTION, SCENE_OFF_BIT, TRAINER, WHAT_WILL)

PLAY_SOUND, STAGES = 0x02005748, 0x18
KEPT, KEPT_OFF = "view-stages-interp.dst", "view-stages-off-interp.dst"
SPLASH, HOWL, SWORDS_DANCE, BULK_UP, GROWL, SCREECH, TICKLE, MUD_SLAP, ROCK_TOMB, SUPERPOWER, OVERHEAT, ANCIENT_POWER = \
	150, 336, 14, 339, 45, 103, 321, 189, 317, 276, 315, 246
ATTACK, DEFENCE, SPEED_STAGE = 1, 2, 3
HYPER_CUTTER, CLEAR_BODY, KEEN_EYE, SAND_ATTACK = 52, 29, 51, 28
LOWEST, HIGHEST = 0, 12
SEED, LANDS = 0x12345678, 0x2B00B1E5   # with the second Rock Tomb and Overheat hit, the player's
TURN = 1500   # frames of a turn at most: until the menu's line


def stage(who: int, which: int, value: int) -> dict:
	return {(who, STAGES + which): bytes([value])}


# Per case: who acts, the move, and what else is written.
CASES = {
	**{f"{name}-{who}": (who, move, {}) for who in (0, 1) for name, move in (
		("up", HOWL), ("up2", SWORDS_DANCE), ("up-both", BULK_UP), ("down", GROWL), ("down2", SCREECH), ("down-both", TICKLE),
		("chance", ROCK_TOMB), ("self", SUPERPOWER), ("self2", OVERHEAT))},
	"highest": (0, SWORDS_DANCE, stage(0, ATTACK, HIGHEST)),
	"nearly-highest": (0, SWORDS_DANCE, stage(0, ATTACK, HIGHEST - 1)),
	"one-highest": (0, BULK_UP, stage(0, ATTACK, HIGHEST)),
	"both-highest": (0, BULK_UP, {**stage(0, ATTACK, HIGHEST), **stage(0, DEFENCE, HIGHEST)}),
	"lowest": (0, GROWL, stage(1, ATTACK, LOWEST)),
	"nearly-lowest": (0, SCREECH, stage(1, DEFENCE, LOWEST + 1)),
	"one-lowest": (0, TICKLE, stage(1, ATTACK, LOWEST)),
	"both-lowest": (0, TICKLE, {**stage(1, ATTACK, LOWEST), **stage(1, DEFENCE, LOWEST)}),
	"chance-lowest": (0, ROCK_TOMB, stage(1, SPEED_STAGE, LOWEST)),
	"self-lowest": (0, SUPERPOWER, {**stage(0, ATTACK, LOWEST), **stage(0, DEFENCE, LOWEST)}),
	"cutter": (0, GROWL, {(1, ABILITY): bytes([HYPER_CUTTER])}), "clear": (0, GROWL, {(1, ABILITY): bytes([CLEAR_BODY])}),
	"keen": (0, SAND_ATTACK, {(1, ABILITY): bytes([KEEN_EYE])}), "cutter-0": (1, GROWL, {(0, ABILITY): bytes([HYPER_CUTTER])}),
	"cutter-tickle": (0, TICKLE, {(1, ABILITY): bytes([HYPER_CUTTER])}),
	"clear-tickle": (0, TICKLE, {(1, ABILITY): bytes([CLEAR_BODY])}),
	"clear-chance": (0, ROCK_TOMB, {(1, ABILITY): bytes([CLEAR_BODY])}),
	"second-lowest": (0, TICKLE, stage(1, DEFENCE, LOWEST)),
	"clear-self": (0, SUPERPOWER, {(0, ABILITY): bytes([CLEAR_BODY])}),
}


def keep_menu(rom: str, off: bool) -> None:
	n = Nds(rom, jit=False)
	n.load(STATES / "two-wild-interp.dst")
	party = bytes(n.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES))

	def before(m: Nds) -> None:
		m.write(BLOCK0 + PARTY_SECTION, party)
		m.write(OPTIONS, u16(m.u16(OPTIONS) & ~SCENE_OFF_BIT | (SCENE_OFF_BIT if off else 0)))

	patched(n, words(229, TRAINER, 0, 0), before=before)
	seen: list[int] = []
	n.hook("exec", MESSAGE_FETCH, lambda a, s: seen.append(n.register("r1")))
	while WHAT_WILL not in seen:
		n.run(1)
	n.run(MENU_SETTLES)
	n.save(STATES / (KEPT_OFF if off else KEPT))


def play(n: Nds, name: str, case: tuple, state: str, seed: int | None = None, watched: tuple = (STAGES, 8)) -> None:
	"""One case: (who, move, writes, and the other's move if not Splash); logs the lines, the sounds and the `watched` bytes."""
	who, move, extra, *other = case
	n.load(STATES / state)
	edits = {**{(b, f): u16(200) for b in (0, 1) for f in (HP, MAX_HP)}, (0, SPEED): u16(99), (1, SPEED): u16(9),
	         **{(b, ABILITY): bytes([0]) for b in (0, 1)}, **moves(who, *[move] * 4), **moves(who ^ 1, *[other[0] if other else SPLASH] * 4), **extra}
	for (b, offset), data in edits.items():
		n.write(BATTLERS + BATTLER_SIZE * b + offset, data)
	n.w32(BATTLE_RNG, seed if seed is not None else LANDS if who == 0 and move in (ROCK_TOMB, OVERHEAT) else SEED)
	log.clear()
	for x, y in (FIGHT, FIRST_MOVE):
		n.touch(x, y)
		n.run(6)
		n.touch(None)
		n.run(40)
	start = n.frame - 46

	def stages() -> str:
		return " ".join(str(v) for b in (0, 1) for v in n.read(BATTLERS + BATTLER_SIZE * b + watched[0], watched[1]))

	last, over = stages(), False
	while not over and n.frame < start + TURN:
		n.run(1)
		if (now := stages()) != last:
			last = now
			log.append((n.frame, "stages", now))
		over = any(kind == "line" and what[1] == WHAT_WILL and f > start + 60 for f, kind, what in log)
	print("\ncase", name if seed is None else f"{name} seed {seed:#x}")
	for f, kind, what in log:
		if f >= start:
			print(f - start, kind, *([f"{what[0]:#x}", what[1]] if kind == "line" else [what]))
	sys.stdout.flush()


log: list[tuple] = []


def opened(rom: str, off: bool) -> tuple[Nds, str]:
	state = KEPT_OFF if off else KEPT
	n = Nds(rom, jit=False)
	n.load(STATES / state)
	n.hook("exec", MESSAGE_FETCH, lambda a, s: log.append((n.frame, "line", (n.register("r0"), n.register("r1")))))
	n.hook("exec", PLAY_SOUND, lambda a, s: log.append((n.frame, "sound", n.register("r0"))))
	return n, state


def main() -> int:
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	words_after = sys.argv[2:]
	off = "off" in words_after
	if words_after[:1] == ["menu"]:
		keep_menu(sys.argv[1], off)
		return 0
	n, state = opened(sys.argv[1], off)
	for name in [w for w in words_after if w != "off"] or CASES:
		play(n, name, CASES[name], state)
	return 0


if __name__ == "__main__":
	sys.exit(main())
