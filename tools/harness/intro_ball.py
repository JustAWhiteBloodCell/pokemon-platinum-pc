#!/usr/bin/env python3
"""Checks the ball's Pokémon in the talk (docs/re/intro.md, The ball), from the saved state at the ball
(talk-s047-interp.dst: the talk at state 47, line 17 printed; made from intro_talk.py's talk-s007 when missing:
NO INFO in the info menu, then A until state 47). The ball is touched
on frame 1 (P). Each frame the talk's state, the top screen's box ink and light above the box, BLDCNT, BLDY and the
colours of main BG palette row 8 are read. Claims, frames from P:
- the box is empty from P + 2; BLDCNT is 0x8B (brightness up on BG0, BG1 and BG3) and BLDY, read after frame f,
  is the whitening the engine's ballPose(f) gives for frame f + 1;
- row 8 changes after the Pokémon shows only on P + 52, 58, ..., 124 (the tint's steps);
- the Pokémon's coloured part (pixels in row 8's colours) has its top left where ballPose puts it on every frame from
  P + 52 to P + 130 on which it is wholly on the screen;
- line 19's first letter shows on P + 213;
- line 19's last press Q: the state moves on B, Q + 4 or Q + 5; the box is empty from B + 1; the light changes on
  B + 5, 7, ..., 35 only (the Pokémon fades out), no pixel is in row 8's colours from B + 35, and line 20's first
  letter shows on B + 103.
With ENGINE_DIR, the pictures tests/intro_test.cpp writes with PT_INTRO_PICTURES (engine_ball_N, N frames after the
press) are compared with the game's top screen on P + N, at 5 bits a colour.
About 4 min. usage: run.sh intro_ball.py ROM [ENGINE_DIR]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from intro_timing import ink, light  # noqa: E402
from message_frame import read_ppm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

TALK_STEP = 0x021D2318
STATE = ROOT / ".harness/states/talk-s047-interp.dst"
SHOTS = (56, 66, 86, 98, 126, 150)
ROW8 = 0x05000100
WIDTH, HEIGHT = 32, 57  # the coloured part of the Pokémon's picture


def pose(f):
	"""The engine's ballPose (src/apps/intro_screen.cpp): (shown, x, y, white) on frame f after the press."""
	white = 0
	if f in (28, 29) or 38 <= f <= 41:
		white = 16
	elif 32 <= f <= 37:
		white = 4 * ((f - 32) // 2 + 1)
	elif 42 <= f < 72:
		white = 16 - (f - 40) // 2
	if f < 52:
		return False, 0, 0, white
	hop = lambda k: 27 * k - 3 * k * k  # noqa: E731
	if f < 88:
		t = (f - 52) // 2
		v = 81 * t - 104 - 9 * t * t // 2
		return True, 104 - min(t, 16), 88 if t >= 17 else 88 - (v >> 1), white
	if f < 108:
		k = (f - 88) // 2
		return True, 88 + 2 * min(k + 1, 9), 88 - hop(k), white
	if f < 128:
		k = (f - 108) // 2
		return True, 106 - 4 * min(k + 1, 9), 88 - hop(k), white
	return True, 70, 88, white


def main() -> int:
	if len(sys.argv) not in (2, 3):
		print(__doc__)
		return 2
	start = ROOT / ".harness/states/talk-s007-interp.dst"
	if not STATE.exists() and not start.exists():
		print("run intro_talk.py first: no", start)
		return 2
	n = Nds(sys.argv[1], battery=ROOT / ".harness/battery/intro_talk", jit=False)
	work = [None]
	n.hook("exec", TALK_STEP, lambda a, s: work.__setitem__(0, work[0] or n.register("r0")))
	if not STATE.exists():
		n.load(str(start))
		n.run(20)
		for key in ("down", "down", "a"):
			n.press(key, frames=4, release=16)
		for _ in range(300):
			n.run(30)
			if n.u32(work[0] + 0x0C) == 47:
				break
			n.press("a", frames=4, release=4)
		n.run(40)
		n.save(str(STATE))
	n.load(str(STATE))
	n.run(2)
	log, tops, press, still, prev = [None], {}, [], 0, None
	for f in range(1, 1800):
		if f <= 6:
			n.touch(128, 100)
		elif f == 7:
			n.touch(None)
		if press and press[-1] <= f < press[-1] + 2:
			n.hold("a")
		else:
			n.hold()
		row = tuple(n.u16(ROW8 + 2 * i) for i in range(1, 16))
		n.run(1, render=1)
		top = n.screens()[:256 * 192 * 3]
		state = n.u32(work[0] + 0x0C) if work[0] else -1
		colours = {tuple((c >> (5 * k)) & 31 for k in range(3)) for c in row}
		box = None
		if 50 <= f <= 131 or (press and f > press[-1]):
			pts = [(x, y) for y in range(192) for x in range(256)
			       if tuple(v >> 3 for v in top[3 * (y * 256 + x):3 * (y * 256 + x) + 3]) in colours]
			box = (min(x for x, _ in pts), min(y for _, y in pts), len(pts)) if pts else (None, None, 0)
		log.append((state, ink(top), light(top), n.u16(0x04000050), n.u16(0x04000054) & 0x1F,
		            tuple(n.u16(ROW8 + 2 * i) for i in range(1, 16)), box))
		if f - 1 in SHOTS:
			tops[f - 1] = bytes(top)
		key = log[-1][:3]
		still = still + 1 if key == prev else 0
		prev = key
		if f > 214 and state == 58 and still == 40:
			press.append(f + 1)
			still = 0
		if state == 61 and log[-1][1] > 0:
			break
	ok = True

	def claim(good, text):
		nonlocal ok
		ok &= good
		print(("ok   " if good else "FAIL ") + text)

	claim(log[2][1] > 0 and all(log[f][1] == 0 for f in range(3, 214)), "the box is empty from P + 2")
	claim(all(log[f][3] == 0x8B for f in range(26, 214)), "BLDCNT is 0x8B from P + 25")
	bad = [f for f in range(1, 213) if log[f][4] != pose(f)[3]]
	claim(not bad, f"BLDY after frame f is ballPose(f)'s whitening: {len(bad)} frames differ {bad[:6]}")
	steps = [f for f in range(52, 213) if log[f][5] != log[f - 1][5]]
	claim(steps == list(range(52, 125, 6)), f"row 8 changes on P + {steps}")
	whole = [f for f in range(53, 132) if pose(f - 1)[2] >= 0 and pose(f - 1)[2] + HEIGHT <= 192]
	bad = [f - 1 for f in whole if log[f][6][:2] != pose(f - 1)[1:3]]
	claim(not bad and len(whole) > 50, f"the Pokémon's top left is ballPose's on {len(whole)} frames: {bad[:6]} differ")
	first = next(f for f in range(3, len(log)) if log[f][1] > 0)
	claim(first - 1 == 213, f"line 19's first letter on P + {first - 1}")
	q = press[-1]
	b = next(f for f in range(q, q + 20) if log[f][0] == 59)
	claim(b - q in (4, 5), f"line 19's last press: the state moves on Q + {b - q}")
	claim(all(log[f][1] == 0 for f in range(b + 1, b + 100)) and log[b][1] > 0, "the box is empty from B + 1")
	changes = [f - b for f in range(b + 1, b + 100) if log[f][2] != log[f - 1][2]]
	claim(changes == list(range(5, 36, 2)), f"the light changes on B + {changes}")
	line = next(f for f in range(b + 1, len(log)) if log[f][1] > 0)
	claim(log[b + 4][6][2] > 0 and all(log[f][6][2] == 0 for f in range(b + 35, line)),
	      "the Pokémon shows on B + 4 and nothing is in row 8's colours from B + 35 to line 20")
	claim(line - b == 103, f"line 20's first letter on B + {line - b}")
	if len(sys.argv) == 3:
		for shot in SHOTS:
			engine = read_ppm(Path(sys.argv[2]) / f"engine_ball_{shot}.ppm")
			top = tops[shot]
			differ = [(x, y) for (x, y), c in engine.items()
			          if tuple(v >> 3 for v in c) != tuple(v >> 3 for v in top[3 * (y * 256 + x):3 * (y * 256 + x) + 3])]
			claim(not differ, f"engine_ball_{shot} matches P + {shot}'s top screen: {len(differ)} pixels differ" +
			      (f", from {min(differ)} to {max(differ)}" if differ else ""))
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
