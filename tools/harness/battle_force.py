#!/usr/bin/env python3
"""Battle state in RAM and forcing the enemy's move (docs/re/battle.md).

	battle_force.py wild-state ROM     make .harness/states/wild-jit.dst: a wild battle from grass-jit.dst, pinned
	battle_force.py prove ROM          in the wild and the trainer battle, force each enemy move and see it used

Import it for battler() and force_enemy(). Prints ids and numbers only. Run through tools/harness/run.sh."""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

STATES = ROOT / ".harness" / "states"
BATTLE_RNG = 0x022C1DE0      # the battle's own LCG, same formula as the field's
BATTLERS = 0x022C5754        # battler 0 (the player's); battler i at + 0xC0 * i
BATTLER_SIZE = 0xC0
MOVE_IDS = 0x022C5AC8        # u16 per battler: the move chosen this turn
MOVE_SLOTS = 0x022C5AD0      # u16 per battler: the slot (0-3) of that move; the battle uses this one
ENEMY = 1
# grass-jit.dst: pinned at the start of the second step, this seed starts a wild battle (encounters.md).
WILD_SEED = 0x3DA95CD2


def battler(n: Nds, i: int) -> dict:
	b = n.read(BATTLERS + BATTLER_SIZE * i, BATTLER_SIZE)
	u16 = lambda o: b[o] | b[o + 1] << 8
	return {"species": u16(0), "level": b[0x34], "hp": u16(0x4C), "max_hp": u16(0x50),
	        "moves": [u16(0x0C + 2 * j) for j in range(4)], "pp": list(b[0x2C:0x30]), "stages": list(b[0x18:0x20])}


def force_enemy(n: Nds, move: int | None = None, target: int | None = None, switch: int | None = None) -> None:
	"""Make the enemy (battler 1, single battles) use the move in slot `move` (0-3) this turn.

	The AI writes its choice once a turn, when the player's menu opens; nothing writes it again before the battle
	reads it, after the player's last input. Call this between the two: any frame of the player's menus."""
	if target is not None or switch is not None:
		raise NotImplementedError("force_enemy: target and switch are not located yet (docs/re/battle.md)")
	if move is None:
		return
	if not 0 <= move <= 3:
		raise ValueError(f"move slot {move} is not 0-3")
	moves = battler(n, ENEMY)["moves"]
	if moves[move] == 0:
		raise ValueError(f"the enemy has no move in slot {move}")
	n.w16(MOVE_SLOTS + 2 * ENEMY, move)
	n.w16(MOVE_IDS + 2 * ENEMY, moves[move])


def tile(n):
	return n.u16(0x021C5CE6), n.u16(0x021C5CEE)


def step(n):
	t = tile(n)
	n.hold("right")
	for _ in range(40):
		n.run(1)
		if tile(n) != t:
			break
	n.hold()
	n.run(16)


def wild_state(a):
	n = Nds(a.rom)
	n.load(STATES / "grass-jit.dst")
	step(n)
	n.pin_rng(WILD_SEED)
	step(n)
	n.run(300)
	if tile(n) != (0, 0):
		raise SystemExit("wild-state: no battle started")
	n.save(STATES / "wild-jit.dst")
	n.load(STATES / "wild-jit.dst")   # a load is not exact (O23); runs start from the loaded state
	print("wild-jit.dst at frame", n.frame, "enemy", battler(n, ENEMY))


def one_turn(n, forced):
	"""Press A (opening text, FIGHT, the first move) until either side's PP falls; force before each press."""
	pp = (battler(n, 0)["pp"], battler(n, ENEMY)["pp"])
	for _ in range(40):
		if forced is not None:
			force_enemy(n, move=forced)
		n.hold("a")
		n.run(6)
		n.hold()
		for _ in range(60):
			n.run(1)
			if (battler(n, 0)["pp"], battler(n, ENEMY)["pp"]) != pp:
				n.run(600)
				return
	raise SystemExit("prove: no turn was taken")


def prove(a):
	n = Nds(a.rom)
	for name, seed in (("wild-jit.dst", 0xF2A74DE4), ("battle-jit.dst", 0xF2A74DE4)):
		for forced in (None, 0, 1):
			n.load(STATES / name)
			n.w32(BATTLE_RNG, seed)
			before = (battler(n, 0), battler(n, ENEMY))
			one_turn(n, forced)
			after = (battler(n, 0), battler(n, ENEMY))
			used = [j for j in range(4) if after[1]["pp"][j] != before[1]["pp"][j]]
			print(f"{name} forced={forced}: enemy used slot {used} (move {[before[1]['moves'][j] for j in used]}), "
			      f"player hp {before[0]['hp']}->{after[0]['hp']}, player stages {after[0]['stages']}", flush=True)


def main():
	p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	sub = p.add_subparsers(dest="cmd", required=True)
	sub.add_parser("wild-state").add_argument("rom")
	sub.add_parser("prove").add_argument("rom")
	a = p.parse_args()
	{"wild-state": wild_state, "prove": prove}[a.cmd](a)


if __name__ == "__main__":
	sys.exit(main())
