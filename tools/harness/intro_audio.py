#!/usr/bin/env python3
"""Checks the talk's sound (docs/re/intro.md, Sound): drives Rowan's talk as intro_talk.py does and logs each call of
the sound routines with its frame, the talk's state and the line printed: a sequence started (0x0200549C), a sound
effect (0x02005748), a fade of the music (0x0200564C) and a cry (0x02005844). Claims:

- the sound effects are 0x5DC, one 0x706 and, while the naming screen is open (state 77), its own 0x5EB and 0x5E2;
- the message printer's and the menus' 0x5DC come while a press is held (4 frames): on its first or second frame (keys
  are read every other frame), but for 2 of 39 on its third, presses that came as a page's last letters printed (not
  looked into); each line gets one for each page: one fewer than the printer's runs for it (a run: its calls with
  no sound between);
- music 0x405 starts 6 frames after line 0's last page sound, and nothing else starts one in the talk;
- the music fades to 0 over 50 frames, 4 frames after line 30's last page sound, once;
- 0x706 comes 23 frames after the ball's touch, and the cry of 427 (0x1AB), once, 127 frames after it.

About 3 min. usage: run.sh intro_audio.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import intro_talk as it  # noqa: E402

MUSIC, SOUND, FADE, CRY = 0x0200549C, 0x02005748, 0x0200564C, 0x02005844
PRINTER, MENU_MOVE, MENU_CHOICE = 0x02002A21, 0x021D1641, 0x021D174D  # return addresses, Thumb bit set
log = []


class Logged(it.Nds):
	"""The talk's run, with every sound call, press, touch and printed line logged."""

	def __init__(self, *args, **kwargs):
		super().__init__(*args, **kwargs)
		self.work = 0
		for name, addr in (("music", MUSIC), ("sound", SOUND), ("fade", FADE), ("cry", CRY)):
			super().hook("exec", addr, self.logger(name))

	def state(self):
		return self.u32(self.work + 0x0C) if self.work else -1

	def logger(self, name):
		return lambda a, s: log.append((self.frame, self.state(), name, self.register("r0"), self.register("r1"),
										 self.register("r14")))

	def press(self, *keys, frames=4, release=4):
		log.append((self.frame, self.state(), "press", keys, 0, 0))
		super().press(*keys, frames=frames, release=release)

	def touch(self, x, y=None):
		if x is not None:
			log.append((self.frame, self.state(), "touch", x, y, 0))
		super().touch(x, y)

	def hook(self, kind, addr, fn, size=1):
		if kind == "exec" and fn is not None and addr in (it.TALK_STEP, it.SAY):
			inner = fn

			def both(a, s):
				if addr == it.TALK_STEP and not self.work:
					self.work = self.register("r0")  # the step's address runs before the talk, with r0 = 0
				if addr == it.SAY:
					log.append((self.frame, self.state(), "say", self.register("r1"), 0, 0))
				inner(a, s)
			fn = both
		super().hook(kind, addr, fn, size)


def main() -> int:
	it.Nds = Logged
	_, _, end = it.drive(sys.argv[1])
	talk = [e for e in log if e[1] >= 0]
	failed = 0

	def check(ok, line):
		nonlocal failed
		failed += not ok
		print(("ok   " if ok else "FAIL ") + line)

	sounds = [e for e in talk if e[2] == "sound"]
	presses = [e[0] for e in talk if e[2] == "press"]
	ids = {e[3] for e in sounds if e[1] != 77}
	named = {e[3] for e in sounds if e[1] == 77}
	check(end == 109, f"the talk ends at state 109 ({end})")
	check(ids == {0x5DC, 0x706} and named <= {0x5EB, 0x5E2} and sum(e[3] == 0x706 for e in sounds) == 1,
		  f"sound effects {sorted(map(hex, ids))}, naming {sorted(map(hex, named))}")
	pressed = [e for e in sounds if e[3] == 0x5DC and e[5] in (PRINTER, MENU_MOVE, MENU_CHOICE)]
	late = [e[0] for e in pressed if not any(0 <= e[0] - p <= 1 for p in presses)]
	held = [e[0] for e in pressed if not any(0 <= e[0] - p <= 3 for p in presses)]
	check(len(pressed) == sum(e[3] == 0x5DC for e in sounds) and not held and len(late) <= 2,
		  f"{len(pressed)} 0x5DC from the printer and the menus, each while a press is held, "
		  f"{len(late)} after its second frame ({late})")
	pages, line, before = {}, None, None
	for e in talk:
		if e[2] in ("press", "touch"):
			continue
		if e[2] == "say" and not (before and before[2] == "say" and before[3] == e[3]):
			line = e[3]
			pages.setdefault(line, [0, 0])[0] += 1
		elif e[2] == "sound" and e[5] == PRINTER:
			pages[line][1] += 1
		before = e
	odd = {k: v for k, v in pages.items() if v[1] != v[0] - 1}
	check(not odd, f"each line's page sounds are its printer calls less one, for lines {sorted(pages)} (off: {odd})")
	starts = [e for e in talk if e[2] == "music" and e[4] != 5]
	last0 = max(e[0] for e in sounds if e[5] == PRINTER and e[0] < starts[0][0]) if starts else None
	check(len(starts) == 1 and starts[0][3] == 0x405 and starts[0][0] - last0 == 6,
		  f"music 0x405 starts once, 6 frames after line 0's last page sound ({[(e[0], hex(e[3])) for e in starts]}, {last0})")
	fades = [e for e in talk if e[2] == "fade"]
	last30 = max(e[0] for e in sounds if e[5] == PRINTER)
	check(len(fades) == 1 and fades[0][3:5] == (0, 50) and fades[0][0] - last30 == 4,
		  f"the music fades to 0 over 50 frames, 4 frames after line 30's last page sound ({fades}, {last30})")
	touch = next(e[0] for e in talk if e[2] == "touch")
	ball = next(e[0] for e in sounds if e[3] == 0x706)
	cries = [e for e in talk if e[2] == "cry"]
	check(ball - touch == 23 and len(cries) == 1 and cries[0][3] == 0x1AB and cries[0][0] - touch == 127,
		  f"0x706 on the touch + {ball - touch}, the cry of {[hex(e[3]) for e in cries]} on + {[e[0] - touch for e in cries]}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
