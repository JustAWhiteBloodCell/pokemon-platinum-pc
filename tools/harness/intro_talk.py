#!/usr/bin/env python3
"""Checks Rowan's talk (docs/re/intro.md, Talk) and the engine's pictures of it (docs/design/intro.md).

The run boots with the harness's fixed clock and an empty battery folder, without the JIT, takes NEW GAME, and drives
the talk: A on each line, NO INFO NEEDED in the info menu, a touch of the Poké Ball, the boy, YES, a name of one
letter, YES, the rival's first given name, YES. It logs the talk's state (work + 0x0C, the work found as the talk
step's first argument) and each line the talk prints (0x021D1510, r1), and saves `.harness/states/talk-sNNN-interp.dst`
at states 2, 7, 90 and 96 (made once; later runs start there). Claims checked:

- The lines in order: 0, 1, then the info menu, 16, 17, the ball, 19, 20, 21, the gender choice, 22, 24, the
  naming screen, 25, 27, 28, the rival menu, 29, 30 (the info menu and yes/no words are menus, not lines).
- The talk ends: state 109.

With ENGINE_DIR, the pictures tests/intro_test.cpp writes with PT_INTRO_PICTURES: the game's top screen once the
page has printed is the same picture in every pixel at 5 bits a colour, but for the two small sprites at the message
box's right end (tiles 26-28, rows 19-22), and on engine_hello the next-page arrow after its text (x 168-183, y
168-183): engine_hello (line 0 on black, state 2), engine_info_menu (state 7),
engine_rival_menu (state 90), engine_rival_yes (state 96, with the first given name).

Prints one line a claim and exits 1 if any differs. About 30 s the first time, then 15 s.
usage: run.sh tools/harness/intro_talk.py ROM [ENGINE_DIR]
"""
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from message_frame import read_ppm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

BATTERY = ROOT / ".harness/battery/intro_talk"
TALK_STEP, SAY = 0x021D2318, 0x021D1510
NAME_BUFFER = 0x022DFA60
SAVED = (2, 7, 90, 96)
LINES = [0, 1, 16, 17, 19, 20, 21, 22, 24, 25, 27, 28, 29, 30]
# (state, frames to wait for the page to print, engine picture)
PICTURES = [(2, 150, "engine_hello"), (7, 60, "engine_info_menu"), (90, 30, "engine_rival_menu"), (96, 60, "engine_rival_yes")]


def state_file(s):
	return ROOT / f".harness/states/talk-s{s:03d}-interp.dst"


def drive(rom_path):
	shutil.rmtree(BATTERY, ignore_errors=True)
	n = Nds(rom_path, battery=BATTERY, jit=False)
	work, lines = [None], []

	def step(a, size):
		if work[0] is None:
			work[0] = n.register("r0")

	def say(a, size):
		if work[0] is not None:
			entry = n.register("r1")
			if not lines or lines[-1] != entry:
				lines.append(entry)

	def state():
		return n.u32(work[0] + 0x0C) if work[0] else -1

	n.run(1995)
	n.press("a", frames=10, release=300)  # the title
	n.press("a", frames=10, release=10)   # NEW GAME
	n.hook("exec", TALK_STEP, step)
	n.hook("exec", SAY, say)
	seen = set()
	for _ in range(400):
		for _ in range(30):
			n.run(1)
			s = state()
			if s in SAVED and s not in seen:
				seen.add(s)
				n.run(12)
				n.save(str(state_file(s)))
		s = state()
		if s == 7:
			n.run(20)
			for key in ("down", "down", "a"):
				n.press(key, frames=4, release=16)
		elif s == 47:
			n.touch(128, 100)
			n.run(6)
			n.touch(None)
		elif s == 90:
			n.run(20)
			for key in ("down", "a"):
				n.press(key, frames=4, release=16)
		elif s > 0:
			n.press("a", frames=4, release=4)
		if n.u16(NAME_BUFFER) == 1 and n.u16(NAME_BUFFER + 2) == 1:
			for key in ("a", "a", "start", "a"):
				n.press(key, frames=4, release=20)
		if s == 109:
			break
	return n, lines, state()


def main() -> int:
	if len(sys.argv) not in (2, 3):
		print(__doc__)
		return 2
	failures = 0

	def check(ok, line):
		nonlocal failures
		print(("ok   " if ok else "FAIL ") + line)
		failures += not ok

	if not all(state_file(s).exists() for s in SAVED):
		n, lines, last = drive(sys.argv[1])
		check(lines == LINES, f"the lines in order: {lines}")
		check(last == 109, f"the talk ends at state 109: {last}")
	else:
		n = Nds(sys.argv[1], battery=BATTERY, jit=False)
		print("skip the lines' order: the states exist (delete .harness/states/talk-s*-interp.dst to run it)")
	if len(sys.argv) == 3:
		folder = Path(sys.argv[2])
		for s, wait, name in PICTURES:
			n.load(str(state_file(s)))
			n.run(wait)
			n.run(2, render=2)
			top = n.screens()[:256 * 192 * 3]
			engine = read_ppm(folder / f"{name}.ppm")
			arrow = name == "engine_hello"
			differ = [(x, y) for (x, y), c in engine.items() if not (208 <= x < 232 and 152 <= y < 184)
			          and not (arrow and 168 <= x < 184 and 168 <= y < 184)
			          and tuple(v >> 3 for v in c) != tuple(v >> 3 for v in top[3 * (y * 256 + x):3 * (y * 256 + x) + 3])]
			check(not differ, f"{name} matches state {s}'s top screen: {len(differ)} pixels differ" +
			      (f", from {min(differ)} to {max(differ)}" if differ else ""))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
