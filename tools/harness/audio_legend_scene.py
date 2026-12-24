#!/usr/bin/env python3
"""The sounds of command 763's Spear Pillar scene (script-commands/700-799.md, Command 763), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 becomes 763 and a cry of species 1; A is
held for 4 frames every EVERY (30) frames from FROM (100). Printed: every sequence started (0x02005748; 0x02005728
sets a pan) and every cry, by the scene's state and the frames since the state began or its message closed
(0x021D4788), and every change of the sequences that play and of their volumes. A music's start (0x0200549C) and fade
(0x0200564C) too. With `story`, 80 1144 and 93 come before 763, as in the story's script. Frames count from the
command. About 3 min.
usage: run.sh tools/harness/audio_legend_scene.py ROM [EVERY FROM] [story]"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_play import playing  # noqa: E402
from menu_legend_draws import CRY, FRAMES, HELD, LAST_STATE, LEGEND, SCENES, SCRIPT_CRY  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SEQUENCE, PANNED, CLOSE = 0x02005748, 0x02005728, 0x021D4788
STORY = (80, 1144, 93)  # what file 236 runs before its 763
MUSIC, FADE = 0x0200549C, 0x0200564C  # start a music; fade it to a volume over frames (intro.md)


def signed(word: int) -> int:
	return word - (1 << 32) if word >> 31 else word


def main() -> int:
	every, first = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 and sys.argv[2].isdigit() else (30, 100)
	before = STORY if "story" in sys.argv else ()
	nds = Nds(sys.argv[1], jit=False)
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, done, ended, state, closed = 0, [], [], (None, 0), None

	def say(what: str) -> None:
		(scene, since), after = state, "" if closed is None else f", {frame - closed} after the close"
		print(f"frame {frame}, state {scene} + {frame - since}{after}: {what}", flush=True)

	def on73(a, n):
		if not done:
			done.append(1)
			nds.write(nds.u32(nds.register("r0") + 8) + 2, words(*before, LEGEND, CRY, SCRIPT_CRY, 0, 2))

	def on_cry(a, n):
		species = nds.register("r0")
		say(f"cry {species}")
		if species == SCRIPT_CRY:
			ended.append(frame)

	def on_scene(scene):
		def run(a, n):
			nonlocal state, closed
			now = nds.u32(nds.register("r0"))
			if now <= LAST_STATE[scene] and state[0] != (scene, now):
				state, closed = ((scene, now), frame), None
		return run

	def on_close(a, n):
		nonlocal closed
		closed = frame

	nds.hook("exec", sc.handler(nds, 73), on73)
	nds.hook("exec", sc.CRY, on_cry)
	nds.hook("exec", CLOSE, on_close)
	nds.hook("exec", SEQUENCE, lambda a, n: say(f"sequence {nds.register('r0')}"))
	nds.hook("exec", PANNED, lambda a, n: say(f"sequence {nds.register('r0')}, pan {signed(nds.register('r1'))}"))
	nds.hook("exec", MUSIC, lambda a, n: say(f"music {nds.register('r0')}"))
	nds.hook("exec", FADE, lambda a, n: say(f"music fade {nds.register('r0')}, {nds.register('r1')}"))
	for scene, at in SCENES.items():
		nds.hook("exec", at, on_scene(scene))
	nds.hold("a")
	nds.run(4)
	nds.hold()
	last = None
	for frame in range(FRAMES):
		if frame >= first:
			nds.hold(*(("a",) if (frame - first) % every < HELD else ()))
		nds.run(1)
		if (now := playing(nds)) != last:
			say("playing " + ", ".join(f"{s} ({v:04X})" for s, v in now))
			last = now
		if ended:
			return 0
	print("the scene did not end")
	return 1


if __name__ == "__main__":
	sys.exit(main())
