#!/usr/bin/env python3
"""The enemy's move choice as a function of the battle generator, checked over pinned seeds (docs/re/battle.md).

	battle_ai.py states ROM              make ai-trainer-interp.dst and ai-wild-interp.dst, 5 frames before the choice
	battle_ai.py prove ROM [--seeds N]   every case below over N seeds each (default 300)

For each seed the battle generator is pinned 5 frames before the choice, the choice runs, and the slot the enemy will
use is read. A case passes when the model below predicts every seed's slot and its number of draws, and the slot
counts pass a chi-square goodness-of-fit test against the model's exact distribution at p >= 0.001. Seeds come from a
fixed Python generator, so a run repeats. Cases that set the trainer's flags run the interpreter. Prints ids and
numbers only. Run through tools/harness/run.sh."""
import argparse
import math
import os
import random
import subprocess
import sys
from itertools import product
from pathlib import Path
from typing import NamedTuple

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

class Case(NamedTuple):
	state: str
	moves: list[int]              # the enemy's move ids, written before the choice
	pp: list[int]
	flags: int | None             # the trainer's flags word, written as it is stored; None leaves the game's
	player: dict[int, int]        # bytes of the player's battler to write first: offset -> value
	model: tuple                  # see predict()


def chances(slots: list[int], threshold: int, change: int) -> list[tuple[int, int, int]]:
	return [(s, threshold, change) for s in slots]


FOUR = [10, 43, 33, 45]           # two damaging moves (power 40, 35) and two stat-lowering ones (Defense, Attack)
DEFENSE_STAGE, ATTACK_STAGE, HP, MAX_HP = 0x1A, 0x19, 0x4C, 0x50
STAT_DOWN = chances([1, 3], 100, 2)   # the first trainer's own flags (0x23): flag 5's chance on 43 and 45
CASES = {
	"trainer-2": Case(TRAINER_STATE, [10, 43, 0, 0], [35, 30, 0, 0], None, {}, ("trainer", chances([1], 100, 2), {})),
	"trainer-4": Case(TRAINER_STATE, FOUR, [30] * 4, None, {}, ("trainer", STAT_DOWN, {})),
	"trainer-flags0": Case(TRAINER_STATE, FOUR, [30] * 4, 0, {}, ("trainer", [], {})),
	# Each flag alone. A flag not listed changed nothing here (flags 2, 4, 6, 8; 30 is not run).
	"flag0-defense0": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 0, {DEFENSE_STAGE: 0}, ("trainer", [], {1: -10})),
	"flag0-attack0": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 0, {ATTACK_STAGE: 0}, ("trainer", [], {3: -10})),
	"flag1": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 1, {}, ("trainer", [], {})),
	"flag1-defense0": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 1, {DEFENSE_STAGE: 0}, ("trainer", [], {2: -1})),
	"flag1-hp1": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 1, {HP: 1, HP + 1: 0}, ("trainer", [], {0: 4, 2: 4})),
	"flag3": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 3, {}, ("trainer", chances([1, 3], 80, 2), {})),
	"flag5": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 5, {}, ("trainer", STAT_DOWN, {})),
	"flag7": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 7, {}, ("trainer", chances([0, 2], 128, 1), {})),
	"flag9": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 9, {}, ("trainer", [], {0: 5, 1: 5, 2: 5, 3: 5})),
	"flag10": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 10, {}, ("trainer", chances([1, 3], 128, 2), {})),
	"flag29": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 29, {}, ("flee",)),
	"flag31-hp20": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 31, {MAX_HP: 100, MAX_HP + 1: 0, HP: 20, HP + 1: 0},
	                    ("flee",)),
	"flag31-hp21": Case(TRAINER_STATE, FOUR, [30] * 4, 1 << 31, {MAX_HP: 100, MAX_HP + 1: 0, HP: 21, HP + 1: 0},
	                    ("trainer", [], {})),
	"wild-4": Case(WILD_STATE, [33, 45, 10, 43], [30] * 4, None, {}, ("uniform", [0, 1, 2, 3])),
	"wild-pp": Case(WILD_STATE, [33, 45, 10, 43], [30, 0, 30, 0], None, {}, ("uniform", [0, 2])),
}
NO_SLOT = 0xFFFF                  # written before each choice; a choice that flees leaves it


def draw_count(model: tuple) -> int:
	"""Generator steps the choice takes: one (wild); four setup draws and nothing more (flee); or four setup draws,
	the chances and the tie-break (trainer)."""
	if model[0] == "uniform":
		return 1
	if model[0] == "flee":
		return 4
	return 4 + len(model[1]) + 1


def scores(model: tuple, moves: list[int]) -> list[int]:
	"""Scores before the chances: 100 for a move, the case's fixed changes, and -1 for an empty slot (never wins)."""
	return [100 + model[2].get(s, 0) if moves[s] else -1 for s in range(4)]


def draws(seed: int, k: int) -> list[int]:
	"""The high halves of the generator's next k states: what each draw returns."""
	out = []
	for _ in range(k):
		seed = lcg_next(seed)
		out.append(seed >> 16)
	return out


def predict(model: tuple, moves: list[int], seed: int) -> int:
	"""The slot chosen. Models:
	("uniform", slots): one draw, modulo the usable slots, in slot order (the wild choice).
	("flee",): four setup draws, then no slot is written.
	("trainer", [(slot, threshold, change)], {slot: change}): four setup draws, one draw per chance in that order
	(a low byte at or above the threshold adds the change), then the tie-break draw: among the slots with the highest
	score, in slot order, the one at the value modulo their count."""
	if model[0] == "uniform":
		slots = model[1]
		return slots[draws(seed, 1)[0] % len(slots)]
	if model[0] == "flee":
		return NO_SLOT
	d = draws(seed, draw_count(model))
	score = scores(model, moves)
	for v, (s, threshold, change) in zip(d[4:], model[1]):
		if v % 256 >= threshold:
			score[s] += change
	top = [s for s in range(4) if score[s] == max(score)]
	return top[d[-1] % len(top)]


def distribution(model: tuple, moves: list[int]) -> dict[int, float]:
	"""The model's exact probabilities, treating each draw as uniform and independent."""
	if model[0] == "uniform":
		return {s: 1 / len(model[1]) for s in model[1]}
	if model[0] == "flee":
		return {NO_SLOT: 1.0}
	out: dict[int, float] = {}
	for passed in product([False, True], repeat=len(model[1])):
		p = 1.0
		score = scores(model, moves)
		for ok, (s, threshold, change) in zip(passed, model[1]):
			p *= (256 - threshold) / 256 if ok else threshold / 256
			score[s] += change if ok else 0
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
	case = CASES[name]
	n = Nds(rom, jit=case.flags is None)   # exec hooks need the interpreter
	if case.flags is not None:
		n.hook("exec", FLAGS_STORE_NEXT, lambda a, s: n.w32(n.u32(BATTLE + AI_WORK) + AI_FLAGS, case.flags))
	gen = random.Random(name)
	enemy = BATTLERS + BATTLER_SIZE * ENEMY
	out = open(out_path, "w")
	for _ in range(seeds):
		seed = gen.getrandbits(32)
		n.load(STATES / case.state)
		for j in range(4):
			n.w16(enemy + 0x0C + 2 * j, case.moves[j])
			n.write(enemy + 0x2C + j, bytes([case.pp[j]]))
		for offset, value in case.player.items():
			n.write(BATTLERS + offset, bytes([value]))
		n.w16(MOVE_SLOTS + 2 * ENEMY, NO_SLOT)
		n.w32(BATTLE_RNG, seed)
		n.run(LEAD + 5)
		steps, x, after = 0, seed, n.u32(BATTLE_RNG)
		while x != after and steps < 64:
			x, steps = lcg_next(x), steps + 1
		out.write(f"{seed:08x} {n.u16(MOVE_SLOTS + 2 * ENEMY)} {steps}\n")
	out.close()
	n.close()


def prove(rom: str, seeds: int) -> int:
	failed = 0
	# One emulator per process: each case runs in its own, several at once.
	WORK.mkdir(parents=True, exist_ok=True)
	paths = {name: WORK / f"battle_ai-{name}.txt" for name in CASES}
	running: dict[str, subprocess.Popen] = {}
	finished: dict[str, tuple[int, str]] = {}
	for name in CASES:
		paths[name].unlink(missing_ok=True)
	queue = list(CASES)
	while queue or running:
		while queue and len(running) < max(1, (os.cpu_count() or 2) // 2):
			name = queue.pop(0)
			running[name] = subprocess.Popen(
				[sys.executable, "-I", __file__, "case", rom, name, "--seeds", str(seeds), "--out", str(paths[name])],
				stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
		name = next(iter(running))
		_, err = running[name].communicate()
		finished[name] = (running.pop(name).returncode, err)
	for name, case in CASES.items():
		moves, model = case.moves, case.model
		code, err = finished[name]
		path = paths[name]
		rows = [line.split() for line in path.read_text().splitlines()] if path.exists() else []
		if code != 0 or len(rows) != seeds:
			print(f"{name}: the run failed ({code}, {len(rows)} of {seeds} seeds)\n{err[-1500:]}")
			failed += 1
			continue
		wrong = [(s, slot) for s, slot, _ in rows if predict(model, moves, int(s, 16)) != int(slot)]
		other_steps = sum(1 for _, _, steps in rows if int(steps) != draw_count(model))
		expected = distribution(model, moves)
		counts = {s: sum(1 for _, slot, _ in rows if int(slot) == s) for s in expected}
		stray = len(rows) - sum(counts.values())
		stat = sum((counts[s] - seeds * p) ** 2 / (seeds * p) for s, p in expected.items())
		p_value = chi2_p(stat, len(expected) - 1) if len(expected) > 1 else 1.0
		ok = not wrong and not stray and not other_steps and p_value >= 0.001
		failed += not ok
		shown = ", ".join(f"slot {s}: {counts[s]} (expected {seeds * p:.0f})" for s, p in sorted(expected.items()))
		print(f"{name}: {'pass' if ok else 'FAIL'}; {seeds - len(wrong)}/{seeds} seeds predicted, "
		      f"{seeds - other_steps} with {draw_count(model)} draws; {shown}; "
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
