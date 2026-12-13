#!/usr/bin/env python3
"""The Great Marsh's battle (docs/re/battle.md, "The Great Marsh's battle"), recorded for the engine.

	battle_marsh.py state ROM               make marsh-wild-interp.dst: a Marsh battle's menu, first turn
	battle_marsh.py record ROM [--out F] [--cases P]   play every case below (or those named P...)
	battle_marsh.py case ROM NAME OUT       one case, as record runs it

The state: from grass-jit.dst (Route 201), save section 6's balls (+ 0x98) are set to 30 and flag 0x967 set,
so the wild battle that battle_force.py's pinned step starts is a Marsh battle; it is saved when its menu
(Ball, Bait, Mud, Run) is up. A case writes the balls (the battle system's + 0x2414) and the wild Pokemon's
fields, pins the battle generator, and plays its actions in order, each by touching its button every second
until the battle draws: b a ball, t bait, m mud, r run. An action closes when no draw comes for IDLE frames;
the case ends after its last action, or when a touch brings no draw (the battle is over). Recorded per action:
every draw as its return address, the catch and flee bytes (context + 0x311C and + 0x311D) and the balls as it
is made. Interpreter (write hooks); about a minute a case, several at once. Prints numbers only."""
import argparse
import os
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLER_SIZE, BATTLERS, STATES, WILD_SEED, step, tile  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
import script_marsh as sm  # noqa: E402

WORK = ROOT / ".harness" / "work"
HERE = Path(__file__).resolve().parent
STATE = "marsh-wild-interp.dst"
CONTEXT = BATTLERS - 0x2D40     # the battle context (battle_doubles.py)
SYSTEM = BATTLE_RNG - 0x2448    # the battle system: its generator at + 0x2448 (battle_turns.py, AI_FLAGS_AT)
BALLS = SYSTEM + 0x2414         # u16: the balls left (the explainer's reading; a throw takes one)
# The bait and mud bytes in the context, 6 at the start (the explainer's reading).
CATCH, FLEE = 0x311C, 0x311D
SPECIES, SPEED, LEVEL, HP, MAX_HP = 0x00, 0x06, 0x34, 0x4C, 0x50
FOE = 1
# Ball, Bait, Run and Mud, as touched.
BUTTONS = {"b": (128, 90), "t": (40, 170), "r": (128, 175), "m": (215, 170)}
IDLE = 900      # frames with no draw that close an action
TRIES = 30      # touches a second apart before the case is called over


class Case(NamedTuple):
	seed: int
	actions: str
	balls: int = 30
	hp: int | None = None   # the wild Pokemon's HP, out of its maximum
	species: int | None = None   # the wild Pokemon made another species: its catch and flee rates
	tie: bool = False   # the wild Pokemon's speed made the lead's


def spread(base: int, k: int, step_: int) -> int:
	return (base + step_ * k) & 0xFFFFFFFF


CASES: dict[str, Case] = {
	# Balls only: the catch with no bait or mud, and the flee test between throws.
	**{f"marsh-balls{k}": Case(spread(0x51A0C3E7, k, 0x2F4051F), "bbbbbbbb") for k in range(8)},
	# Bait then balls, mud then balls: the bytes each moves, and their effect on the catch and the flee.
	**{f"marsh-bait{k}": Case(spread(0x6B2E19D1, k, 0x30516A1), "tttbbbbb") for k in range(8)},
	**{f"marsh-mud{k}": Case(spread(0x7C93F205, k, 0x2F4051F), "mmmbbbbb") for k in range(8)},
	# Every kind in turn, then a run that always works.
	**{f"marsh-mixed{k}": Case(spread(0x8D07AB13, k, 0x30516A1), "tmtbmbr") for k in range(6)},
	# The last ball: with 2 left, the battle ends when the second misses.
	**{f"marsh-last{k}": Case(spread(0x9E61D52B, k, 0x2F4051F), "bbb", balls=2) for k in range(6)},
	# The wild Pokemon at 1 HP: the HP factor of the catch.
	**{f"marsh-weak{k}": Case(spread(0xAF3C8E61, k, 0x30516A1), "bbbbb", hp=1) for k in range(6)},
	# Wooper (194) catches at the first ball more often than not: species 115 (catch rate 45, flee rate 150)
	# and 130 (45, 60) take more turns, with bait and mud pushing each byte to its limits.
	**{f"marsh-hard{k}": Case(spread(0xB0E4A2D7, k, 0x2F4051F), "bbbbbbbb", species=115) for k in range(8)},
	**{f"marsh-slow{k}": Case(spread(0xB1F07A45, k, 0x30516A1), "m" * 7 + "b" * 7, species=130)
	   for k in range(8)},
	**{f"marsh-fed{k}": Case(spread(0xB2A3C619, k, 0x2F4051F), "t" * 7 + "b" * 7, species=130)
	   for k in range(8)},
	# A run, first and after bait: it always works, with no draw.
	**{f"marsh-run{k}": Case(spread(0xB4C7E93D, k, 0x2F4051F), "r" if k % 2 == 0 else "tr")
	   for k in range(4)},
	**{f"marsh-hardlast{k}": Case(spread(0xB3D15E8B, k, 0x30516A1), "mmbbb", balls=2, species=130)
	   for k in range(6)},
	# The wild Pokemon at the lead's speed: the sorts a tie adds to a turn.
	**{f"marsh-tie{k}": Case(spread(0xB4C2E971, k, 0x2F4051F), "tmbbbbbb", species=115, tie=True) for k in range(6)},
	**{f"marsh-tierun{k}": Case(spread(0xB5A0D3C7, k, 0x30516A1), "tr", species=115, tie=True) for k in range(3)},
}


def make_state(rom: str) -> None:
	n = Nds(rom, jit=False)
	n.load(STATES / "grass-jit.dst")
	field = sm.section(n, sm.FIELD)
	n.w16(field + sm.BALLS, 30)
	n.write(sm.FLAG_BYTE, bytes([n.read(sm.FLAG_BYTE, 1)[0] | 1 << sm.MARSH_FLAG % 8]))
	step(n)
	n.pin_rng(WILD_SEED)
	step(n)
	n.run(600)
	if tile(n) != (0, 0):
		raise SystemExit("state: no battle started")
	n.save(STATES / STATE)
	print(STATE, "at frame", n.frame, "balls", n.u16(BALLS), "bytes", n.read(CONTEXT + CATCH, 2).hex(),
	      "foe", n.u16(BATTLERS + BATTLER_SIZE + SPECIES), n.read(BATTLERS + BATTLER_SIZE + LEVEL, 1)[0])


def run_case(rom: str, name: str, out: Path) -> None:
	case = CASES[name]
	n = Nds(rom, jit=False)
	n.load(STATES / STATE)
	foe = BATTLERS + BATTLER_SIZE * FOE
	n.w16(BALLS, case.balls)
	if case.hp is not None:
		n.w16(foe + HP, case.hp)
	if case.species is not None:
		n.w16(foe + SPECIES, case.species)
	if case.tie:
		n.w16(foe + SPEED, n.u16(BATTLERS + SPEED))
	n.w32(BATTLE_RNG, case.seed)
	draws: list[str] = []
	last = [n.frame]

	def on_draw(a, s):
		# The bytes and balls as the draw is made: they are freed as the battle ends.
		catch, flee = n.read(CONTEXT + CATCH, 2)
		draws.append(f"{n.register('r14'):08x}:{catch}:{flee}:{n.u16(BALLS)}")
		last[0] = n.frame

	level = n.read(foe + LEVEL, 1)[0]
	lines = [f"case {name}", f"seed {case.seed:08x}",
	         f"foe {n.u16(foe + SPECIES)} {level} {n.u16(foe + HP)} {n.u16(foe + MAX_HP)}",
	         f"start {n.u16(BALLS)} {n.read(CONTEXT + CATCH, 1)[0]} {n.read(CONTEXT + FLEE, 1)[0]}"]
	n.hook("write", BATTLE_RNG, on_draw, size=4)
	over = False
	for action in case.actions:
		draws.clear()
		for _ in range(TRIES):
			n.touch(*BUTTONS[action])
			n.run(4)
			n.touch(None)
			n.run(56)
			if draws:
				break
		if not draws:
			over = True
			break
		while n.frame - last[0] < IDLE:
			n.run(30)
		lines.append(f"action {action} {' '.join(draws)}")
	n.hook("write", BATTLE_RNG, None)
	lines.append(f"over {int(over)}")
	out.write_text("\n".join(lines) + "\n")
	n.close()


# The record's first line; the replay refuses a file without it, so another kind of record is not misread.
# Raise the number whenever a line gains or loses a field.
FORMAT = "format battle_marsh 1"


# Cases run side by side, at most this many: each emulator holds about 200 MB (docs/harness.md, Memory).
JOBS = max(2, min(6, (os.cpu_count() or 4) // 2))


def wait_for_room(jobs: list) -> None:
	"""Block until fewer than JOBS of the started cases still run."""
	while True:
		running = [p for _, p in jobs if p.poll() is None]
		if len(running) < JOBS:
			return
		running[0].wait()


def record(rom: str, out: Path) -> None:
	WORK.mkdir(parents=True, exist_ok=True)
	jobs = []
	for name in CASES:
		part = WORK / f"marsh-{name}.txt"
		part.unlink(missing_ok=True)  # a case that fails must not leave an earlier run's record
		command = [sys.executable, "-I", str(HERE / "battle_marsh.py"), "case", rom, name, str(part)]
		jobs.append((part, subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)))
		wait_for_room(jobs)
	for part, p in jobs:
		p.wait()
	out.write_text(FORMAT + "\n" + "".join(part.read_text() for part, _ in jobs if part.exists()))
	print(f"wrote {out}: {sum(1 for part, _ in jobs if part.exists())} of {len(jobs)} cases")


def main() -> None:
	p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	sub = p.add_subparsers(dest="command", required=True)
	s = sub.add_parser("state")
	s.add_argument("rom")
	r = sub.add_parser("record")
	r.add_argument("rom")
	r.add_argument("--out", type=Path, default=WORK / "marsh.txt")
	r.add_argument("--cases", default="", help="record only the cases whose names start with this")
	c = sub.add_parser("case")
	c.add_argument("rom")
	c.add_argument("name")
	c.add_argument("out", type=Path)
	a = p.parse_args()
	if a.command == "state":
		make_state(a.rom)
	elif a.command == "case":
		run_case(a.rom, a.name, a.out)
	else:
		for name in [k for k in CASES if not k.startswith(a.cases)]:
			del CASES[name]
		record(a.rom, a.out)


if __name__ == "__main__":
	main()
