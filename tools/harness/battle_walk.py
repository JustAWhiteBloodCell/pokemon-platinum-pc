#!/usr/bin/env python3
"""Walks into Route 201's grass with the field generator pinned before every step, recorded for the engine's replay
(tests/play_test.cpp, PT_WILD_WALK; docs/re/encounters.md, The engine's rule).

	battle_walk.py record ROM [--walks N] [--out FILE]   N walks from grass-jit.dst, a block of lines each

Each walk loads grass-jit.dst (zone 342, tile (115, 854), facing right) and takes 1 to 4 steps right, releasing the pad
after each. The walk's seed for each step is pinned when the field's encounter check (0x021D249C, overlay 5) starts,
which it does once a step, on the frame the player arrives, before the encounter's first draw: every step but the last has a seed whose first draw fails any check, and the last a seed whose
first three draws pass the first-steps gate and both rate checks. Recorded: the step counter (0x0229F9F0) at the start
and after each step, the tile after each step and whether a battle started; for a battle, its generator's seed
(written from 0x0223C323), both battlers as the battle starts, and both after the first turn, the player pressing A
(FIGHT, then move slot 0) and the enemy choosing for itself, read when the next turn's choice draws or 300 frames
after a faint. Prints numbers only. Interpreter; run through run.sh."""
import argparse
import os
import random
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, STATES, tile  # noqa: E402
from battle_turns import battler_line  # noqa: E402
from battle_wild import FIELD, SEED_LR, STEPS  # noqa: E402
from nds import ROOT, Nds, lcg_next  # noqa: E402

HERE = Path(__file__).resolve().parent


def buckets(seed: int, n: int) -> list[int]:
	out, x = [], seed
	for _ in range(n):
		x = lcg_next(x)
		out.append((x >> 16) // 656)
	return out


def walk_seeds(rnd: random.Random, steps: int) -> list[int]:
	seeds = []
	while len(seeds) < steps - 1:
		s = rnd.getrandbits(32)
		if buckets(s, 1)[0] >= 30:
			seeds.append(s)
	while True:
		s = rnd.getrandbits(32)
		b = buckets(s, 3)
		if b[0] < 5 and b[1] < 30 and b[2] < 30:
			return seeds + [s]


CHECK = 0x021D249C   # the field's encounter check: once a step, as the player arrives (encounters.md)


def one_step(n: Nds, seed: int) -> None:
	armed = [True]

	def pin(a, s):
		if armed[0]:
			n.w32(FIELD, seed)
			armed[0] = False

	n.hook("exec", CHECK, pin)
	n.hold("right")
	x = tile(n)[0]
	for _ in range(40):
		n.run(1)
		if tile(n)[0] != x:
			break
	n.hold()
	n.run(40)
	n.hook("exec", CHECK, None)
	if armed[0]:
		raise SystemExit("battle_walk: the encounter check did not run on a step")


CHOICE = 0x02260E1B   # return address of a wild choice's draw: the next turn's menu is open (battle.md)


def first_turn(n: Nds) -> None:
	"""Press A until a side's PP falls, then wait for the turn's end: the next choice's draw, or 300 frames after a
	battler's HP reaches 0."""
	hp = lambda i: n.u16(BATTLERS + BATTLER_SIZE * i + 0x4C)
	pp = lambda: (n.read(BATTLERS + 0x2C, 4), n.read(BATTLERS + BATTLER_SIZE + 0x2C, 4))
	before = pp()
	for _ in range(60):
		n.hold("a")
		n.run(6)
		n.hold()
		for _ in range(60):
			n.run(1)
			if pp() != before:
				break
		if pp() != before:
			break
	else:
		raise SystemExit("battle_walk: no turn was taken")
	chose = [False]
	n.hook("write", BATTLE_RNG, lambda a, s: chose.__setitem__(0, True) if n.register("r14") == CHOICE else None, size=4)
	fainted = None
	for f in range(3000):
		n.run(1)
		if chose[0]:
			break
		if fainted is None and (hp(0) == 0 or hp(1) == 0):
			fainted = f
		if fainted is not None and f - fainted >= 300:
			break
	n.hook("write", BATTLE_RNG, None, size=4)


def run_batch(rom: str, walks: list[list[int]], out: Path) -> None:
	n = Nds(rom, jit=False)
	lines = []
	for seeds in walks:
		n.load(STATES / "grass-jit.dst")
		battle_seed: list[int] = []
		n.hook("write", BATTLE_RNG, lambda a, s: battle_seed.append(n.u32(BATTLE_RNG))
		       if n.register("r14") == SEED_LR else None, size=4)
		lines.append(f"walk {n.read(STEPS, 1)[0]} " + " ".join(f"{s:08x}" for s in seeds))
		started = False
		for k, seed in enumerate(seeds):
			one_step(n, seed)
			if k == len(seeds) - 1:
				n.run(300)   # a battle's screen takes this long to replace the field (battle_wild.py)
			if tile(n) == (0, 0):
				started = True
				lines.append(f"step 0 0 {n.read(STEPS, 1)[0]} 1")
				break
			x, z = tile(n)
			lines.append(f"step {x} {z} {n.read(STEPS, 1)[0]} 0")
		n.hook("write", BATTLE_RNG, None, size=4)
		if not started:
			continue
		lines.append(f"battle {battle_seed[0] if battle_seed else 0:08x}")
		lines.append(f"start {battler_line(n, 0)} {battler_line(n, 1)}")
		first_turn(n)
		lines.append(f"turn {battler_line(n, 0)} {battler_line(n, 1)}")
	out.write_text("\n".join(lines) + "\n")
	n.close()


def record(rom: str, count: int, out: Path) -> int:
	rnd = random.Random(201)
	walks = [walk_seeds(rnd, rnd.randint(1, 4)) for _ in range(count)]
	workers = max(1, min(count, (os.cpu_count() or 2) // 2))
	parts = [ROOT / ".harness" / "work" / f"battle_walk-{i}.txt" for i in range(workers)]
	procs = []
	for i in range(workers):
		batch = walks[i::workers]
		args = [",".join(f"{s:08x}" for s in w) for w in batch]
		procs.append(subprocess.Popen([str(HERE / "run.sh"), __file__, "batch", rom, str(parts[i]), *args],
		                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True))
	failed = 0
	for p in procs:
		_, err = p.communicate()
		if p.returncode != 0:
			failed += 1
			print(f"a batch failed\n{err[-1500:]}")
	lines = [line for part in parts if part.exists() for line in part.read_text().splitlines()]
	out.write_text("\n".join(lines) + "\n")
	battles = sum(1 for line in lines if line.startswith("battle "))
	walked = sum(1 for line in lines if line.startswith("walk "))
	print(f"recorded {walked} of {count} walks, {battles} with a battle, in {out}")
	return 1 if failed or walked != count else 0


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("command", choices=["record", "batch"])
	ap.add_argument("rom")
	ap.add_argument("rest", nargs="*")
	ap.add_argument("--walks", type=int, default=24)
	ap.add_argument("--out", type=Path, default=ROOT / "build" / "battle_walk.txt")
	a = ap.parse_args()
	if a.command == "batch":
		run_batch(a.rom, [[int(s, 16) for s in w.split(",")] for w in a.rest[1:]], Path(a.rest[0]))
		return 0
	return record(a.rom, a.walks, a.out)


if __name__ == "__main__":
	sys.exit(main())
