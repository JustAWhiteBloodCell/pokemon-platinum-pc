#!/usr/bin/env python3
"""What the title screen and the main menu play (docs/design/title-screen.md, Sounds). Boots from a copy of a battery
save with the fixed clock and ends the opening with A, then for each case reads the sequence players every frame and
logs each change, a fade's start and end, each sound asked for and each cry:
- `start`: A at the title, then Down, Up, Up and Down past the ends, B, back at the title;
- `go`: A at the title, then A on CONTINUE;
- `wait`: no key at the title, until the opening plays again.
Interpreter, about 4 min in all. usage: run.sh tools/harness/audio_title.py ROM BATTERY [CASE...]
  BATTERY  a folder holding desmume/<rom name>.dsv; copied, never written"""
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_play import playing  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

COPY = ROOT / ".harness/battery/audio_title"
SOUND = 0x02005748
FADE = 0x021BEAF8  # a music fade's countdown (script-commands/000-099.md, Commands 84 and 85)
CASES = {
	"start": [(None, 200), ("a", 250), ("down", 40), ("down", 40), ("down", 40), ("down", 40), ("up", 40), ("up", 40),
			  ("up", 40), ("up", 40), ("b", 300)],
	"go": [(None, 200), ("a", 250), ("a", 400)],
	"wait": [(None, 2700)],
}


def title(nds: Nds) -> None:
	nds.run(1995)
	nds.press("a", frames=10, release=0)


def main() -> int:
	rom, battery, wanted = sys.argv[1], Path(sys.argv[2]), sys.argv[3:] or list(CASES)
	shutil.rmtree(COPY, ignore_errors=True)
	shutil.copytree(battery, COPY)
	nds = Nds(rom, jit=False, battery=COPY)
	state = nds.checkpoint("audio-title", title, str(battery))
	frame, log = [0], []
	nds.hook("exec", SOUND, lambda a, n: log.append((frame[0], "sound", nds.register("r0"))))
	nds.hook("exec", sc.CRY, lambda a, n: log.append((frame[0], "cry", nds.register("r0"))))
	for case in wanted:
		nds.load(str(state))
		frame[0], last, fading = 0, None, 0
		log.clear()
		for key, frames in CASES[case]:
			log.append((frame[0], "key", key))
			for f in range(frames):
				nds.hold(*([key] if key and f < 4 else []))
				nds.run(1)
				frame[0] += 1
				now = playing(nds)
				left = nds.u32(FADE)
				if (left != 0) != (fading != 0):
					log.append((frame[0], "fade", left))
				fading = left
				if now != last:
					log.append((frame[0], "players", now))
					last = now
		print(f"== {case}", flush=True)
		for entry in log:
			print("  ", *entry, flush=True)
	return 0


if __name__ == "__main__":
	sys.exit(main())
