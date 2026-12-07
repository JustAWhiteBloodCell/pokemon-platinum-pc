#!/usr/bin/env python3
"""The enemy's move choice as a function of the battle generator, checked over pinned seeds (docs/re/battle.md).

	battle_ai.py states ROM              make ai-trainer-interp.dst and ai-wild-interp.dst, 5 frames before the choice
	battle_ai.py prove ROM [--seeds N]   every case below over N seeds each (default 300); all five cases at 300
	                                     took 2.5 minutes on 2026-12-07 (the zeroed-flags case runs the interpreter)

For each seed the battle generator is pinned 5 frames before the choice, the choice runs, and the slot the enemy will
use is read. A case passes when the model below predicts every seed's slot, and the slot counts pass a chi-square
goodness-of-fit test against the model's exact distribution at p >= 0.001. Seeds come from a fixed Python generator,
so a run repeats. Prints ids and numbers only. Run through tools/harness/run.sh."""
import argparse
import math
import random
import subprocess
import sys
from itertools import product
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, ENEMY, MOVE_SLOTS, STATES  # noqa: E402
from nds import ROOT, Nds, lcg_next  # noqa: E402

BATTLE = BATTLE_RNG - 0x2448          # the generator sits at +0x2448 of the battle's own block
AI_WORK = 0x30                        # pointer in that block to the trainer AI's work area
AI_FLAGS = 0x360                      # in the work area: the flags word the scoring walks
FLAGS_STORE_NEXT = 0x0221FCDA         # the instruction after the flags word is stored
WILD_DRAW_LR = 0x02260E1B             # return address of the wild choice's one draw
TRAINER_STATE, WILD_STATE = "ai-trainer-interp.dst", "ai-wild-interp.dst"
WORK = ROOT / ".harness" / "work"     # a case's results go to a file: the library prints to stdout too
LEAD = 5                              # frames between a state and the choice's first draw
CHANCE_THRESHOLD = 100                # a chance draw whose low byte is >= this adds BONUS to its move
BONUS = 2

# name: (state, enemy move ids, PP per slot, zero the trainer flags, model)
# Models: ("trainer", slots that take a chance draw) or ("uniform", usable slots).
CASES = {
	"trainer-2": (TRAINER_STATE, [10, 43, 0, 0], [35, 30, 0, 0], False, ("trainer", [1])),
	"trainer-4": (TRAINER_STATE, [10, 43, 33, 45], [30] * 4, False, ("trainer", [1, 3])),
	"trainer-flags0": (TRAINER_STATE, [10, 43, 33, 45], [30] * 4, True, ("trainer", [])),
	"wild-4": (WILD_STATE, [33, 45, 10, 43], [30] * 4, False, ("uniform", [0, 1, 2, 3])),
	"wild-pp": (WILD_STATE, [33, 45, 10, 43], [30, 0, 30, 0], False, ("uniform", [0, 2])),
}


def draws(seed: int, k: int) -> list[int]:
	"""The high halves of the generator's next k states: what each draw returns."""
	out = []
	for _ in range(k):
		seed = lcg_next(seed)
		out.append(seed >> 16)
	return out


def predict(model: tuple, moves: list[int], seed: int) -> int:
	kind, slots = model
	if kind == "uniform":                  # one draw, modulo the usable slots, in slot order
		return slots[draws(seed, 1)[0] % len(slots)]
	d = draws(seed, 4 + len(slots) + 1)    # four setup draws, one per chance slot, then the tie-break
	score = [100 if moves[s] else -1 for s in range(4)]   # an empty slot never wins
	for v, s in zip(d[4:], slots):
		if v % 256 >= CHANCE_THRESHOLD:
			score[s] += BONUS
	top = [s for s in range(4) if score[s] == max(score)]
	return top[d[-1] % len(top)]


def distribution(model: tuple, moves: list[int]) -> dict[int, float]:
	"""The model's exact probabilities, treating each draw as uniform and independent."""
	kind, slots = model
	if kind == "uniform":
		return {s: 1 / len(slots) for s in slots}
	p_bonus = (256 - CHANCE_THRESHOLD) / 256
	out: dict[int, float] = {}
	for bonus in product([False, True], repeat=len(slots)):
		p = math.prod(p_bonus if b else 1 - p_bonus for b in bonus)
		score = [100 if moves[s] else -1 for s in range(4)]
		for b, s in zip(bonus, slots):
			score[s] += BONUS if b else 0
		top = [s for s in range(4) if score[s] == max(score)]
		for s in top:
			out[s] = out.get(s, 0) + p / len(top)
	return out


def chi2_p(stat: float, df: int) -> float:
	"""Upper tail of the chi-square distribution: Q(df/2, stat/2), by the series for the lower gamma."""
	a, x = df / 2, stat / 2
	if x <= 0:
		return 1.0
	term = total = 1 / a
	k = 1
	while term > total * 1e-15:
		term *= x / (a + k)
		total += term
		k += 1
	return max(0.0, 1 - math.exp(-x + a * math.log(x) - math.lgamma(a)) * total)


def make_states(rom: str) -> None:
	n = Nds(rom, jit=False)
	for source, name in (("battle-jit.dst", TRAINER_STATE), ("wild-jit.dst", WILD_STATE)):
		n.load(STATES / source)
		start = n.frame
		first = []
		target = WILD_DRAW_LR if name == WILD_STATE else None
		def on_draw(a, s):
			if not first and (target is None or n.register("r14") == target):
				first.append(n.frame - start)
		if target is None:   # the trainer choice: the first draw after the menu opens comes from its setup
			n.hook("exec", 0x0221FC92, lambda a, s: first.append(n.frame - start) if not first else None)
		else:
			n.hook("write", BATTLE_RNG, on_draw, size=4)
		_presses(n, start, 1500, lambda: bool(first))
		if target is None:
			n.hook("exec", 0x0221FC92, None)
		else:
			n.hook("write", BATTLE_RNG, None, size=4)
		if not first:
			raise RuntimeError(f"{source}: no AI choice within 1,500 frames")
		n.load(STATES / source)
		_presses(n, n.frame, first[0] - LEAD, lambda: False)
		n.save(STATES / name)
		print(f"{name}: {first[0] - LEAD} frames into {source}, the choice {LEAD} frames later")
	n.close()


def _presses(n: Nds, start: int, until: int, stop) -> None:
	"""A once a second (6 frames held), the battle's text and menus moving on, until `until` frames or stop()."""
	while n.frame - start < until and not stop():
		left = until - (n.frame - start)
		n.hold("a"); n.run(min(6, left)); n.hold()
		left = until - (n.frame - start)
		for _ in range(min(54, left)):
			n.run(1)
			if stop():
				return


def run_case(rom: str, name: str, seeds: int, out_path: Path) -> None:
	state, moves, pp, zero_flags, _ = CASES[name]
	n = Nds(rom, jit=not zero_flags)
	if zero_flags:
		n.hook("exec", FLAGS_STORE_NEXT, lambda a, s: n.w32(n.u32(BATTLE + AI_WORK) + AI_FLAGS, 0))
	gen = random.Random(name)
	enemy = BATTLERS + BATTLER_SIZE * ENEMY
	out = open(out_path, "w")
	for _ in range(seeds):
		seed = gen.getrandbits(32)
		n.load(STATES / state)
		for j in range(4):
			n.w16(enemy + 0x0C + 2 * j, moves[j])
			n.write(enemy + 0x2C + j, bytes([pp[j]]))
		n.w16(MOVE_SLOTS + 2 * ENEMY, 0xFFFF)
		n.w32(BATTLE_RNG, seed)
		n.run(LEAD + 5)
		out.write(f"{seed:08x} {n.u16(MOVE_SLOTS + 2 * ENEMY)}\n")
	out.close()
	n.close()


def prove(rom: str, seeds: int) -> int:
	failed = 0
	for name, (_, moves, _, _, model) in CASES.items():
		# One emulator per process: each case runs in its own.
		WORK.mkdir(parents=True, exist_ok=True)
		path = WORK / f"battle_ai-{name}.txt"
		path.unlink(missing_ok=True)
		r = subprocess.run([sys.executable, "-I", __file__, "case", rom, name, "--seeds", str(seeds), "--out", str(path)],
		                   capture_output=True, text=True)
		rows = [line.split() for line in path.read_text().splitlines()] if path.exists() else []
		if r.returncode != 0 or len(rows) != seeds:
			print(f"{name}: the run failed ({r.returncode}, {len(rows)} of {seeds} seeds)\n{r.stderr[-1500:]}")
			failed += 1
			continue
		wrong = [(s, slot) for s, slot in rows if predict(model, moves, int(s, 16)) != int(slot)]
		expected = distribution(model, moves)
		counts = {s: sum(1 for _, slot in rows if int(slot) == s) for s in expected}
		stray = len(rows) - sum(counts.values())
		stat = sum((counts[s] - seeds * p) ** 2 / (seeds * p) for s, p in expected.items())
		p_value = chi2_p(stat, len(expected) - 1) if len(expected) > 1 else 1.0
		ok = not wrong and not stray and p_value >= 0.001
		failed += not ok
		shown = ", ".join(f"slot {s}: {counts[s]} (expected {seeds * p:.0f})" for s, p in sorted(expected.items()))
		print(f"{name}: {'pass' if ok else 'FAIL'}; {seeds - len(wrong)}/{seeds} seeds predicted; {shown}; "
		      f"chi-square {stat:.2f}, df {len(expected) - 1}, p {p_value:.3f}")
		for s, slot in wrong[:5]:
			print(f"  seed {s}: slot {slot}, the model says {predict(model, moves, int(s, 16))}")
	return 1 if failed else 0


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("command", choices=["states", "prove", "case"])
	ap.add_argument("rom")
	ap.add_argument("name", nargs="?", choices=list(CASES))
	ap.add_argument("--seeds", type=int, default=300)
	ap.add_argument("--out", type=Path, help="case: where to write each seed and its slot")
	a = ap.parse_args()
	if a.command == "states":
		make_states(a.rom)
		return 0
	if a.command == "case":
		run_case(a.rom, a.name, a.seeds, a.out)
		return 0
	return prove(a.rom, a.seeds)


if __name__ == "__main__":
	sys.exit(main())
