"""When a new page's letters come after the press that turns to it (docs/re/options.md, The press that turns the page),
after a page that a key had sped and after one that none had, at MID.
    tools/harness/run.sh tools/harness/field_turn_page.py ROM
field_match.py's walk from a new game to a page of Route 201's long scene. The page prints with no key, or with one tap;
then A is pressed, for 1 to 6 frames, on both frames of a pass. A letter shows as the message window's pixels change;
frames count from the page sound. Checks the rule in `expected` and exits 1 if a run differs. About 2 min.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_match as fm  # noqa: E402
import make_states as ms  # noqa: E402
from nds import DEFAULT_RTC, ROOT, Nds  # noqa: E402

PLAY, PAGE_SOUND = 0x02005748, 1500  # a sound asked for; the page's
START = 12740                        # the message of two pages shows at about 12,752
TAP_LONG, SPED_AT, PRESS = 6, 12790, 12940  # the tap that speeds the first page; the press that turns it, all out by then
SEEN = 24                            # frames looked at after the press
SCREEN_W, RGB, WINDOW_X, WINDOW_Y = 256, 3, (20, 226), (152, 184)
WAIT = 4                             # frames a letter at MID


def window(n: Nds) -> bytes:
	rgb = n.screens()
	return b"".join(rgb[(y * SCREEN_W + WINDOW_X[0]) * RGB:(y * SCREEN_W + WINDOW_X[1]) * RGB] for y in range(*WINDOW_Y))


def expected(sped: bool, held: int) -> list:
	"""The letters and spaces, in frames from the sound, which comes a frame after the key is read: the first, then one a
	frame as long as the key was held on the frame before, then one a wait."""
	out = [1 if sped else 2]
	while out[-1] < SEEN:
		out.append(out[-1] + (1 if out[-1] <= held else WAIT))
	return out


def main() -> int:
	n = fm.Logged(sys.argv[1], jit=False, rtc=DEFAULT_RTC, battery=str(ROOT / ".harness/battery/field_match"))
	n.load(ms.STATES / "newgame-jit.dst")
	kept = ROOT / ".harness/scratch/ec/turn_page.dst"
	with open("/dev/null", "w") as nowhere:
		n.start, n.stop, n.out = n.frame, START, nowhere
		try:
			ms.battle(fm.Steps(n))
		except fm.Enough:
			pass
		n.out = None
	at = n.now()
	n.save(kept)
	sounds, wrong = [], 0
	n.hook("exec", PLAY, lambda _a, _s: sounds.append(n.register("r0")), 2)
	for sped in (False, True):
		for late in (0, 1):
			for long in (1, 2, 4, 6):
				n.load(kept)
				press = PRESS + late
				holds = [(press, press + long)] + ([(SPED_AT, SPED_AT + TAP_LONG)] if sped else [])
				frames, turned, before = [], None, None
				for f in range(at, press + SEEN):
					sounds.clear()
					Nds.hold(n, *(("a",) if any(a <= f < b for a, b in holds) else ()))
					Nds.run(n, 1, render=1 if f >= press - 1 else 0)
					if f >= press and PAGE_SOUND in sounds:
						turned = f
					if f >= press - 1:
						now = window(n)
						if turned is not None and now != before:
							frames.append(f - turned)
						before = now
				# A space changes no pixel, so every frame seen has to be in the rule, and the first two to agree.
				down_to = press + long - 1 - turned if turned is not None else -1
				held = (down_to + 1) // 2 * 2  # the second frame of the last pass it was read down in; passes begin at -1
				rule = expected(sped, held)
				letters = [f for f in frames if f > 0]
				good = turned is not None and bool(letters) and letters[:2] == rule[:2] and set(letters) <= set(rule)
				wrong += turned is not None and not good
				print(f"{'sped' if sped else 'no key'}, pressed at +{late} for {long}: turned at "
				      f"{None if turned is None else turned - press}, changes {frames}, rule {rule[:8]}"
				      f"{'' if good or turned is None else ' DIFFERS'}")
	return 1 if wrong else 0


if __name__ == "__main__":
	sys.exit(main())
