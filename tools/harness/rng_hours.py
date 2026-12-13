#!/usr/bin/env python3
"""Wild grass slots by the hour (docs/re/encounters.md, "The hour"): the species each slot gives with the clock set to
one hour, from grass-jit.dst (record 140, Route 201), as battle_wild.py makes its battles.

	rng_hours.py ROM [HOUR ...] [--trials N] [--pick I,...]   prints "hour slot species" per battle

Each trial loads grass-jit.dst, fixes the clock at 2026-01-01 HOUR:00:00 (desmume_harness_fix_rtc), and makes the
encounter step with a seed the rule says starts a battle; the slot comes from the slot draw's value (value / 656
against the slot table), the species from the wild battler. Prints numbers only."""
import argparse
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLERS, BATTLER_SIZE, STATES, step, tile  # noqa: E402
from battle_wild import FIELD, QUIET, SLOT_LR, STEPS, battle_starts  # noqa: E402
from nds import Nds, lcg_draws  # noqa: E402

SLOT_STARTS = (20, 40, 50, 60, 70, 80, 85, 90, 94, 98, 99)


def slot_of(value: int) -> int:
	b = value // 656
	return sum(1 for start in SLOT_STARTS if b >= start)


def trial(n: Nds, hour: int, seed: int) -> str:
	n.load(STATES / "grass-jit.dst")
	n.lib.desmume_harness_fix_rtc(2026, 1, 1, hour, 0, 0)
	step(n)
	n.write(STEPS, bytes([5]))
	log: list[tuple[int, int]] = []
	n.hook("write", FIELD, lambda a, s: log.append((n.register("r14"), n.u32(FIELD))), size=4)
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
	slots = [v for lr, v in log if lr == SLOT_LR]
	if tile(n) != (0, 0) or not slots:
		return f"{hour} none"
	species = int.from_bytes(n.read(BATTLERS + BATTLER_SIZE, 2), "little")
	return f"{hour} {slot_of(slots[0] >> 16)} {species}"


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("rom")
	ap.add_argument("hours", type=int, nargs="*", default=[2, 7, 12, 18, 21])
	ap.add_argument("--trials", type=int, default=30)
	ap.add_argument("--pick", default="", help="comma-separated indices of the seeds to run")
	a = ap.parse_args()
	rnd = random.Random(11)
	seeds: list[int] = []
	while len(seeds) < a.trials:
		s = rnd.getrandbits(32)
		if battle_starts(s):
			seeds.append(s)
	if a.pick:
		seeds = [seeds[int(i)] for i in a.pick.strip(",").split(",")]
	n = Nds(a.rom, jit=False)
	for hour in a.hours:
		for seed in seeds:
			print(trial(n, hour, seed), flush=True)
	n.close()
	return 0


if __name__ == "__main__":
	sys.exit(main())
