#!/usr/bin/env python3
"""Checks the timing of Rowan's talk (docs/re/intro.md, Timing), which tests/intro_test.cpp steps.

The run boots with the harness's fixed clock and an empty battery folder, without the JIT, and takes NEW GAME. The
talk's state is read as intro_talk.py reads it. After every frame from the first letter of line 0 (frame 0, the first
frame its box shows), the message box's dark pixels (INK, rows 152-183) and the top screen's brightness above the box
are counted. A is held from HOLD_FROM to HOLD_TO, and pressed for two frames when the box has not changed for 40 frames.
Claims checked:

- line 0's first page: before HOLD_FROM the box changes only on frames that are a multiple of 4 from frame 0 (a letter
  every 4 frames; a space changes nothing; the first letter shows over frames 0 and 1) on its first line, and 3 frames
  after the line break then every 4 frames on its second;
- from at most 3 frames after the hold to the page's end, while A is held, no 2 frames in a row pass without a change
  but where a space falls (a letter a frame);
- a press P (its first frame held) turns the page: the next page's first letter shows at P + 3;
- after the last page's press P, the screen above the box has under 2% of its full light to P + 16 (a faint change
  shows at P + 10, not looked into), then brightens
  on the frames P + 9 + 8L for L 1 to 16, and on no others to P + 160, and line 1's first letter shows at P + 141.

About 3 min. usage: run.sh intro_timing.py ROM
"""
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

BATTERY = ROOT / ".harness/battery/intro_timing"
TALK_STEP = 0x021D2318
HOLD_FROM, HOLD_TO = 100, 130


def ink(top: bytes, rows: range = range(152, 184)) -> int:
	return sum(1 for y in rows for x in range(16, 240)
	           if top[(y * 256 + x) * 3] < 120 and top[(y * 256 + x) * 3 + 2] < 120)


def light(top: bytes) -> int:
	return sum(top[(y * 256 + x) * 3 + 1] for y in range(0, 140, 2) for x in range(0, 256, 2))


def main() -> int:
	shutil.rmtree(BATTERY, ignore_errors=True)
	n = Nds(sys.argv[1], battery=BATTERY, jit=False)
	work = [None]
	n.hook("exec", TALK_STEP, lambda a, s: work.__setitem__(0, work[0] or n.register("r0")))
	n.run(1995)
	n.press("a", frames=10, release=300)  # the title
	n.press("a", frames=10, release=10)   # NEW GAME
	start, presses, log = None, [], []
	still, prev = 0, None
	for f in range(3000):
		n.run(1, render=1)
		top = n.screens()[:256 * 192 * 3]
		state = n.u32(work[0] + 0x0C) if work[0] else -1
		box = ink(top)
		if start is None:
			if state == 2 and box < 1000:
				start = f
			else:
				continue
		k = f - start
		log.append((k, box, light(top), state, ink(top, range(168, 184))))
		if k == HOLD_FROM:
			n.hold("a")
		elif k == HOLD_TO:
			n.hold()
		still = still + 1 if (box, log[-1][2]) == prev else 0
		prev = (box, log[-1][2])
		if presses and k == presses[-1] + 1:
			n.hold()
		if k > HOLD_TO and still == 40 and len(presses) < 2:
			presses.append(k + 1)  # held during the next two frames
			n.hold("a")
			still = 0
		if len(presses) == 2 and k > presses[1] + 160:
			break
	ok = True

	def claim(good: bool, text: str) -> None:
		nonlocal ok
		ok &= good
		print(("ok   " if good else "FAIL ") + text)

	at = {k: (b, l, second) for k, b, l, _, second in log}
	changes = [k for k in range(1, len(log)) if at[k][0] != at[k - 1][0]]
	before = [k for k in changes if k < HOLD_FROM]
	turn = next(k for k in before if at[k][2] != at[k - 1][2])  # the second line's first letter
	first_line, second_line = [k for k in before if 1 < k < turn], [k for k in before if k >= turn]
	claim(all(k % 4 == 0 for k in first_line) and all((k - turn) % 4 == 0 for k in second_line) and turn % 4 == 3,
	      f"line 0: a letter every 4 frames from frame 0 (the first shows over frames 0 and 1), the second line's "
	      f"first 3 frames after its break: {before}")
	page_end = max(k for k in changes if k < presses[0])
	held = [k for k in changes if HOLD_FROM < k <= page_end]
	gaps = [b - a for a, b in zip(held, held[1:])]
	claim(bool(held) and held[0] <= HOLD_FROM + 3 and all(g <= 2 for g in gaps),
	      f"held A from {HOLD_FROM + 1}: a letter a frame (2 at a space): {held}")
	first = min(k for k in changes if k > presses[0])
	claim(first == presses[0] + 3, f"the second page's first letter {first - presses[0]} frames after the press")
	p = presses[1]
	full = at[p + 150][1]
	dim = max(at[k][1] for k in range(p, p + 17))
	claim(dim < full / 50, f"under 2% of the full light to the press + 16: {dim} of {full}")
	brighter = [k - p for k in range(p + 17, p + 160) if at[k][1] > at[k - 1][1]]
	claim(brighter == [9 + 8 * level for level in range(1, 17)], f"brighter on frames {brighter} after the press")
	letters = [k for k in range(p + 138, min(p + 160, len(log))) if at[k][0] != at[k - 1][0]]
	claim(bool(letters) and letters[0] == p + 141, f"line 1's first letter {letters[0] - p if letters else None} "
	      "frames after the press")
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
