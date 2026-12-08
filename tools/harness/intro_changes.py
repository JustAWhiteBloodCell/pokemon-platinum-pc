#!/usr/bin/env python3
"""Checks the talk's figure changes (docs/re/intro.md, Figure changes), from intro_talk.py's state at the rival's
YES/NO (talk-s096-interp.dst; run intro_talk.py first). Frames count from a press's first held frame P. Each frame
the top screen's light above the box (intro_timing.light), the box's ink and the talk's state are read. Claims:
- YES (a menu's press): the box is empty from P + 2; the light changes on P + 6, 8, ..., 36 only (the rival fades
  out in 16 steps) to the bare background's, then on P + 46, ..., 76 only (Rowan fades in); line 30's first letter
  shows on P + 145, after 62 frames in a state with no change;
- line 30's last press Q (a line's press): the state moves on B, Q + 4 or Q + 5 by the press's frame parity (the
  game reads keys every other frame; the survey in intro.md saw 5); the light changes on B + 5, ..., 35 only; the
  box keeps the page to B + 38 and is empty from B + 39; the light changes again on B + 107, ..., 137 only (the
  player fades in); the state reaches 107 on B + 202 (S);
- the closing, from S: the light above the box changes on S + 3, 21, 39 and 57 only (the shrink's steps, colours 14
  and 15 of the player's row), then the screen's top-left pixel is the background's darkened by the DS's master
  brightness at levels 2, 5, 7, 10, 13 and 16 on S + 79, 81, ..., 89.
With ENGINE_DIR, the shrink's pictures tests/intro_test.cpp writes with PT_INTRO_PICTURES are compared with the
game's top screen on S + 3, 21, 39 and 57, at 5 bits a colour.
About 5 min. usage: run.sh intro_changes.py ROM [ENGINE_DIR]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from intro_timing import ink, light  # noqa: E402
from message_frame import read_ppm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

TALK_STEP = 0x021D2318
SHRINK = (3, 21, 39, 57)
DARK = (2, 5, 7, 10, 13, 16)
STATE = ROOT / ".harness/states/talk-s096-interp.dst"


def main() -> int:
	if not STATE.exists():
		print("run intro_talk.py first: no", STATE)
		return 2
	n = Nds(sys.argv[1], battery=ROOT / ".harness/battery/intro_talk", jit=False)
	work = [None]
	n.hook("exec", TALK_STEP, lambda a, s: work.__setitem__(0, work[0] or n.register("r0")))
	n.load(str(STATE))
	n.run(60)
	log, press, still, prev, tops, closing = [None], [], 0, None, {}, None
	for f in range(1, 3000):
		if f <= 2 or (press and press[-1] <= f < press[-1] + 2):
			n.hold("a")
		else:
			n.hold()
		n.run(1, render=1)
		top = n.screens()[:256 * 192 * 3]
		state = n.u32(work[0] + 0x0C) if work[0] else -1
		log.append((state, ink(top), light(top)))
		still = still + 1 if log[-1] == prev else 0
		prev = log[-1]
		if state == 101 and still == 40:  # line 30's page printed: the next page
			press.append(f + 1)
			still = 0
		if state == 107 and closing is None:
			closing = f
		if closing is not None:
			tops[f - closing] = bytes(top)
			if f - closing >= 100:
				break
	ok = True

	def claim(good, text):
		nonlocal ok
		ok &= good
		print(("ok   " if good else "FAIL ") + text)

	def changes(a, b):
		return [f for f in range(a, b) if log[f][2] != log[f - 1][2]]

	claim(all(log[f][1] == 0 for f in range(3, 140)), "YES: the box is empty from P + 2")
	claim(changes(4, 44) == list(range(7, 38, 2)), f"YES: the rival fades out on P + 6 to 36: {changes(4, 44)}")
	claim(changes(44, 140) == list(range(47, 78, 2)), f"YES: Rowan fades in on P + 46 to 76: {changes(44, 140)}")
	first = next(f for f in range(80, 300) if log[f][1] > 0)
	claim(first == 146, f"YES: line 30's first letter on P + {first - 1}")
	q = next(p for p in press if any(log[f][0] == 102 for f in range(p, p + 8)))
	b = next(f for f in range(q, q + 20) if log[f][0] == 102)
	claim(b - q in (4, 5), f"line 30's last press: the state moves on Q + {b - q} (4 or 5 by the press's frame parity)")
	claim(changes(b + 1, b + 60) == list(range(b + 5, b + 36, 2)),
	      f"the light changes on B + 5 to 35: {[f - b for f in changes(b + 1, b + 60)]}")
	gone = next(f for f in range(b, b + 100) if log[f][1] == 0)
	claim(gone == b + 39, f"the box empties on B + {gone - b}")
	claim(changes(b + 60, b + 200) == list(range(b + 107, b + 138, 2)),
	      f"the light changes on B + 107 to 137: {[f - b for f in changes(b + 60, b + 200)]}")
	end = next((f for f in range(b, len(log)) if log[f][0] == 107), None)
	claim(end == b + 202, f"state 107 on B + {end - b if end else None}")
	s = closing
	claim(changes(s + 1, s + 78) == [s + k for k in SHRINK],
	      f"the shrink's steps on S + {[f - s for f in changes(s + 1, s + 78)]}")
	back = [v >> 3 for v in tops[0][0:3]]
	dark = [[v - (v * level >> 4) for v in back] for level in DARK]
	seen = [[v >> 3 for v in tops[79 + 2 * k][0:3]] for k in range(len(DARK))]
	steady = all(tops[80 + 2 * k][0:3] == tops[79 + 2 * k][0:3] for k in range(len(DARK) - 1))
	claim(seen == dark and steady and tops[78][0:3] == tops[0][0:3],
	      f"the fade to black on S + 79, ..., 89: {seen}, levels {DARK} give {dark}")
	if len(sys.argv) == 3:
		for k, at in enumerate(SHRINK):
			engine = read_ppm(Path(sys.argv[2]) / f"engine_shrink_{k + 1}.ppm")
			top = tops[at]
			differ = [(x, y) for (x, y), c in engine.items()
			          if tuple(v >> 3 for v in c) != tuple(v >> 3 for v in top[3 * (y * 256 + x):3 * (y * 256 + x) + 3])]
			claim(not differ, f"shrink step {k + 1} matches S + {at}'s top screen: {len(differ)} pixels differ" +
			      (f", from {min(differ)} to {max(differ)}" if differ else ""))
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
