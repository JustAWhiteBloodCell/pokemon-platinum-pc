#!/usr/bin/env python3
"""Checks how looks outside the look table are drawn (docs/re/looks.md), from grass-jit.dst (Route 201).

Boards: the route sign, look 94, is object record 3 there. Each case writes a look of 91 to 96 into that record, then
opens the menu and the party screen and comes back, which makes the field's objects again from their records. The
sign's part of the picture must differ for each of the six looks, and look 94 must give the picture of the control.

Variable looks: event person 6 of the route (look 101) is hidden by flag 377. Each case clears the flag, walks into the
next town and back, so the route's people are made again from its events, and reads the look of the record made for
that person. The control must give variable 0x4020's value (97), and with the byte at block 0 + 0x80 set to 1 (the
player's gender, a guess) the game writes 0 into the variable and the person must be made with look 0.

Prints one line a case and exits 1 if any differs. About 40 s. usage: run.sh tools/harness/character_looks.py ROM
[--shots]
"""
import hashlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/grass-jit.dst"
# Heap addresses of make_states.py's run (CPUE rev 0, JIT): the player's facing word, which object records follow,
# 0x128 bytes apart, a record's look 0x18 bytes before the next record's facing; the saved variables and flags
# (game-scripts.md); save block 0 (saves.md: money at +0x7C is 0x0227E22C).
PLAYER = 0x022A1A40
RECORD, LOOK = 0x128, 0x10
VARIABLES = 0x0227EF5C
FLAGS = VARIABLES + 288 * 2
GENDER = 0x0227E1B0 + 0x80
SIGN_RECORD = 3
SIGN_REGION = (0, 80, 64, 136)  # x0, y0, x1, y1 of the top screen around the sign
PERSON_FLAG = 377


def look_address(record):
	return PLAYER - 0x28 + record * RECORD + LOOK


def hold(nds, steps):
	for keys, frames in steps:
		nds.hold(*keys)
		nds.run(frames)
	nds.hold()


def board(nds, look):
	nds.load(STATE)
	if look is not None:
		nds.w16(look_address(SIGN_RECORD), look)
	hold(nds, [(["x"], 4), ([], 40), (["a"], 4), ([], 150), (["b"], 4), ([], 200)])
	nds.run(6, render=4)
	rgb = nds.screens()
	x0, y0, x1, y1 = SIGN_REGION
	part = b"".join(rgb[(y * 256 + x0) * 3:(y * 256 + x1) * 3] for y in range(y0, y1))
	return hashlib.sha256(part).hexdigest()[:12], nds


def variable_look(nds, gender):
	nds.load(STATE)
	flag = FLAGS + PERSON_FLAG // 8
	nds.write(flag, bytes([nds.read(flag, 1)[0] & ~(1 << PERSON_FLAG % 8)]))
	if gender is not None:
		nds.write(GENDER, bytes([gender]))
	hold(nds, [(["left"], 72), ([], 4), (["down"], 232), ([], 4), (["up"], 232), ([], 4), (["left"], 40), ([], 30)])
	looks = [nds.u16(look_address(r)) for r in range(1, 12)]
	return looks, nds.u16(VARIABLES + 2 * 0x20)


def main():
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	shots = "--shots" in sys.argv
	nds = Nds(sys.argv[1])
	failed = False
	control, _ = board(nds, None)
	seen = {}
	for look in range(91, 97):
		picture, _ = board(nds, look)
		if shots:
			nds.screenshot(ROOT / f".harness/shots/look-{look}.png")
		seen[look] = picture
	distinct = len(set(seen.values())) == 6
	same = seen[94] == control
	print(f"boards 91-96 on the sign: {'six pictures' if distinct else 'pictures repeat'}, "
	      f"94 {'as' if same else 'unlike'} the control", flush=True)
	failed |= not (distinct and same)
	for gender, want in ((None, 97), (1, 0)):
		looks, value = variable_look(nds, gender)
		ok = value == want and want in looks
		print(f"look 101 with byte +0x80 {'as saved' if gender is None else gender}: variable 0x4020 = {value}, "
		      f"records {looks}: {'ok' if ok else f'expected look {want}'}", flush=True)
		failed |= not ok
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
