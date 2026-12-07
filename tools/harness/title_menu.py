#!/usr/bin/env python3
"""Checks the engine's main menu (docs/design/title-screen.md, Main menu) against the game's. Boots from a copy of a
battery save with the fixed clock, ends the opening with A at frame 1,995, presses A at the title 300 frames later,
and traces the menu's backdrop colour (BG palette colour 0) and the cursor frame's pulsing colour (row 3, colour 6)
every frame. The menu's frame 0 is 8 frames before the backdrop is first set (title-screen.md, Main menu); from then
the pulse must follow apps::cursorRed. Then the top screen's rows above y 128 (CONTINUE and NEW GAME) must equal
pt_title's pictures of the frame before, as the screen shows the palette a frame late: at menu frame 60 with the
cursor on CONTINUE, and at frame 100 after Down at frame 80, with the cursor on NEW GAME. Every pixel is compared at
5 bits a colour.

Prints the counts; exits 1 on any difference. About 40 s with the JIT.
usage: run.sh tools/harness/title_menu.py ROM BATTERY CONTINUE.ppm NEWGAME.ppm
  BATTERY  a folder holding desmume/<rom name>.dsv; copied, never written
  CONTINUE.ppm, NEWGAME.ppm  pt_title --menu 0 --frame 59 and --menu 1 --frame 99, with --save matching BATTERY
"""
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402

COPY = ROOT / ".harness/battery/title_menu"
BACKDROP, PULSE = 0x05000000, 0x05000000 + 3 * 32 + 6 * 2
LEAD = 8          # menu frames before the backdrop is set
ROWS = 128        # the picture's rows compared: CONTINUE and NEW GAME


def red(frame: int) -> int:
	t = frame % 60
	return 1 + t // 2 * 2 if t < 30 else 31 - (t - 30) // 2 * 2


def differ(n: Nds, ppm) -> int:
	w, _, rgb = ppm
	top = n.screens()[:256 * 192 * 3]
	return sum(any(a >> 3 != b >> 3 for a, b in zip(rgb[3 * i:3 * i + 3], top[3 * i:3 * i + 3])) for i in range(w * ROWS))


def main() -> int:
	rom, battery, first, second = sys.argv[1], Path(sys.argv[2]), read_ppm(sys.argv[3]), read_ppm(sys.argv[4])
	shutil.rmtree(COPY, ignore_errors=True)
	shutil.copytree(battery, COPY)
	n = Nds(rom, battery=COPY)
	n.run(1995)
	n.press("a", frames=10, release=300)
	n.hold("a")
	trace = [(BACKDROP, 2), (PULSE, 2)]
	seen = n.run(10, trace=trace)
	n.hold()
	seen += n.run(150, trace=trace)
	words = [struct.unpack("<HH", r) for r in seen]
	start = next(i for i, (b, _) in enumerate(words) if b != 0) - LEAD
	wrong = [i - start for i in range(start + LEAD, len(words)) if words[i][1] != (0x5380 | red(i - start))]
	print("menu frame 0 at", start, "frames after A; pulse frames off apps::cursorRed:", wrong[:5], len(wrong))
	failed = bool(wrong)
	now = len(words) - start
	for want, press, ppm in ((60, None, first), (100, 80, second)):
		if press is not None:
			n.run(press - now)
			n.press("down", frames=4, release=0)
			now = press + 4
		n.run(want - now, render=8)
		now = want
		count = differ(n, ppm)
		print(f"menu frame {want}: {count} pixels differ")
		failed |= count != 0
	n.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
