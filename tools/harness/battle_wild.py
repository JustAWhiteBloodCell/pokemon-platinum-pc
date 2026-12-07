#!/usr/bin/env python3
"""Wild Pokémon as the game builds them after the encounter's slot draw, recorded for the engine (docs/re/battle.md,
"The wild Pokémon").

	battle_wild.py record ROM [--trials N] [--out FILE]   N wild battles from grass-jit.dst, one line each

Each trial loads grass-jit.dst, takes one step, sets the step counter (0x0229F9F0) to 5 so the first-steps gate does
not draw, and makes the second step as rng_encounters.py dist does: a quiet seed pinned for the step's own draws, then
a seed the encounter rule says starts a battle, pinned for the encounter code's. Logged with a write hook on the field generator
(interpreter): the generator's state after the slot draw (return 0x0224190B), the draws until the battle starts and
their return addresses, the battle generator's seed (written from 0x0223C323), and the wild battler's 0xC0 bytes.
Seeds come from random.Random(5) and are kept only when the rule predicts a battle; a trial without one is reported.
Prints numbers only. Run with the host's Python: each trial batch runs in its own process through run.sh."""
import argparse
import os
import random
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, STATES, step, tile  # noqa: E402
from nds import ROOT, Nds, lcg_draws, lcg_next  # noqa: E402

HERE = Path(__file__).resolve().parent
FIELD = 0x021BFB14
STEPS = 0x0229F9F0
SLOT_LR, SEED_LR = 0x0224190B, 0x0223C323
QUIET = 0x12345678     # pinned first: its step makes 3 draws before the encounter code and starts no battle


def battle_starts(seed: int) -> bool:
	"""The encounter rule for record 140 past the first steps: two rate checks at 30 (encounters.md)."""
	x = seed
	values = []
	for _ in range(2):
		x = lcg_next(x)
		values.append(x >> 16)
	return all(v // 656 < 30 for v in values)


def run_batch(rom: str, seeds: list[int], out: Path) -> None:
	n = Nds(rom, jit=False)
	lines = []
	for seed in seeds:
		n.load(STATES / "grass-jit.dst")
		step(n)
		n.write(STEPS, bytes([5]))
		log: list[tuple[int, int]] = []
		battle_seed: list[int] = []
		n.hook("write", FIELD, lambda a, s: log.append((n.register("r14"), n.u32(FIELD))), size=4)
		n.hook("write", BATTLE_RNG, lambda a, s: battle_seed.append(n.u32(BATTLE_RNG))
		       if n.register("r14") == SEED_LR else None, size=4)
		# A pin's own writes are logged too; only draws after the slot draw are kept, so they do not matter.
		# As rng_encounters.py dist: the step's own draws come from QUIET, then the encounter code's from the seed.
		n.pin_rng(QUIET)
		n.hold("right")
		x = tile(n)[0]
		for _ in range(30):
			n.run(1)
			if lcg_draws(QUIET, n.u32(FIELD), 10) == 3:
				break
		n.pin_rng(seed)
		for _ in range(40):
			n.run(1)
			if tile(n)[0] != x:
				break
		n.hold()
		n.run(300)
		n.hook("write", FIELD, None, size=4)
		n.hook("write", BATTLE_RNG, None, size=4)
		slot = [i for i, (lr, _) in enumerate(log) if lr == SLOT_LR]
		if tile(n) != (0, 0) or not slot or not battle_seed:
			lines.append(f"none {seed:08x}")
			continue
		after = log[slot[0] + 1:]
		draws = " ".join(f"{lr:08x}:{v:08x}" for lr, v in after[:600])
		enemy = n.read(BATTLERS + BATTLER_SIZE, BATTLER_SIZE).hex()
		lines.append(f"wild {seed:08x} {log[slot[0]][1]:08x} {battle_seed[0]:08x} {enemy} {draws}")
	out.write_text("\n".join(lines) + "\n")
	n.close()


def record(rom: str, trials: int, out: Path) -> int:
	rnd = random.Random(5)
	seeds = []
	while len(seeds) < trials:
		s = rnd.getrandbits(32)
		if battle_starts(s):
			seeds.append(s)
	workers = max(1, (os.cpu_count() or 2) // 2)
	batches = [seeds[i::workers] for i in range(workers)]
	parts = [ROOT / ".harness" / "work" / f"battle_wild-{i}.txt" for i in range(workers)]
	procs = [subprocess.Popen([str(HERE / "run.sh"), __file__, "batch", rom, str(parts[i]), *(f"{s:08x}" for s in b)],
	                          stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
	         for i, b in enumerate(batches) if b]
	failed = 0
	for p in procs:
		_, err = p.communicate()
		if p.returncode != 0:
			failed += 1
			print(f"a batch failed\n{err[-1500:]}")
	lines = [line for part in parts if part.exists() for line in part.read_text().splitlines()]
	out.write_text("\n".join(lines) + "\n")
	none = sum(1 for line in lines if line.startswith("none"))
	print(f"recorded {len(lines) - none} wild battles of {trials} trials ({none} without one) in {out}")
	return 1 if failed or none else 0


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("command", choices=["record", "batch"])
	ap.add_argument("rom")
	ap.add_argument("rest", nargs="*")
	ap.add_argument("--trials", type=int, default=120)
	ap.add_argument("--out", type=Path, default=ROOT / "build" / "battle_wild.txt")
	a = ap.parse_args()
	if a.command == "batch":
		run_batch(a.rom, [int(s, 16) for s in a.rest[1:]], Path(a.rest[0]))
		return 0
	return record(a.rom, a.trials, a.out)


if __name__ == "__main__":
	sys.exit(main())
