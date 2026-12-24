#!/usr/bin/env python3
"""Command 87's sequence as the field's music (docs/design/play-audio.md, Command 87), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to each case's commands, and
each frame the playing sequences, their players' fade levels (+2 of the player's record, 0.1 dB) and the current music
(u16 at 0x021BEB04) are read.
Checked, for each case: what plays and is the current music at the end; and that 84 and 85 fade 87's sequence, in a
straight line (each 10 frames within 3% of full), and leave the house's music at its level.
Interpreter, about 2 min. usage: run.sh tools/harness/audio_seventh.py ROM [CASE...]"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_battle_music import Bed  # noqa: E402
from audio_play import COUNT, PLAYER_SIZE, PLAYERS  # noqa: E402
from script_commands import words  # noqa: E402

CURRENT, HOUSE, SEVENTH, OTHER = 0x021BEB04, 1004, 1200, 1098
PLAY, STOP, RESTART, SET_MUSIC, STOP_SOUND, FADE, BACK, WARP, WAIT, END = 87, 81, 82, 80, 74, 84, 85, 190, 3, 2
FRAMES, LINE = 420, 60
PAUSE = words(WAIT, 45, 0x8004)  # 90 frames
START = words(PLAY, SEVENTH)
CASES = {
	"fades": START + words(FADE, 0, LINE // 2) + words(BACK, LINE // 2) + words(END),
	"81": START + PAUSE + words(STOP, 0) + words(END),
	"81 first, 82": words(STOP, 0) + START + PAUSE + words(RESTART) + words(END),
	"82": START + PAUSE + words(RESTART) + words(END),
	"80": START + PAUSE + words(SET_MUSIC, OTHER) + words(END),
	"74": START + PAUSE + words(STOP_SOUND, SEVENTH) + words(END),
	"warp": START + words(WARP, 411, 0, 5, 6, 1) + PAUSE + words(END),
	"warp elsewhere": START + words(WARP, 245, 0, 41, 33, 1) + PAUSE + words(END),
	"later fades": START + PAUSE + words(FADE, 0, LINE // 2) + words(BACK, LINE // 2) + words(END),
}
# What plays at the end, and the current music.
ENDS = {
	"fades": ({HOUSE, SEVENTH}, SEVENTH), "later fades": ({HOUSE, SEVENTH}, SEVENTH), "81": ({HOUSE}, 0),
	"81 first, 82": ({HOUSE}, HOUSE), "82": ({HOUSE, SEVENTH}, HOUSE), "80": ({OTHER, SEVENTH}, OTHER),
	"74": ({HOUSE}, SEVENTH), "warp": ({HOUSE, SEVENTH}, SEVENTH), "warp elsewhere": ({1062}, 1062),
}


def straight(levels: list) -> bool:
	"""Whether the levels rise from silence to the last one in a straight line over LINE frames."""
	full = 10 ** (levels[-1] / 200)
	part = [0 if v < -1000 else 10 ** (v / 200) / full for v in levels]
	start = max(k for k, v in enumerate(part) if v == 0)
	return all(abs(v - min(1, (k - start) / LINE)) <= 0.03 for k, v in enumerate(part) if k >= start)


def main() -> int:
	failed = 0
	bed = Bed(sys.argv[1])
	nds = bed.nds
	for name in sys.argv[2:] or CASES:
		nds.load(str(bed.state))
		done = []

		def replace(a, n):
			if not done:
				done.append(nds.frame)
				nds.write(nds.u32(nds.register("r0") + 8) + 2, CASES[name])

		nds.hook("exec", sc.handler(nds, 73), replace)
		nds.hold("a")
		nds.run(4)
		nds.hold()
		print(f"== {name}", flush=True)
		last, levels, house = None, [], set()
		for f in range(FRAMES):
			nds.run(1)
			on = {}
			for k in range(COUNT):
				r = nds.read(PLAYERS + PLAYER_SIZE * k, PLAYER_SIZE)
				if r[0] & 1:
					on[struct.unpack_from("<I", r, 12)[0]] = struct.unpack_from("<h", r, 2 + 16)[0]
			levels.append(on.get(SEVENTH, 0))
			house.add(on.get(HOUSE, -1))
			now = (sorted(on), nds.u16(CURRENT))
			if now != last or (("fades" in name or "warp" in name) and f % 10 == 0):
				print("  ", f, "plays", on, "current", now[1], flush=True)
				last = now
		nds.hook("exec", sc.handler(nds, 73), None)
		ok = (set(last[0]), last[1]) == ENDS[name]
		if "fades" in name:
			ok = ok and straight(levels) and house == {-1}
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
