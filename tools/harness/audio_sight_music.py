#!/usr/bin/env python3
"""The music that plays as a trainer sees the player (docs/design/play-audio.md, The trainers' music), by command 234,
from the state of audio_battle_music.py: the script gives one Pokémon, runs 234, waits 60 frames and starts the
trainer's battle by 229. The sound players are read each frame.
A paused sequence stays in its player.
Checked: for the first trainer of each class, 234 plays the music that the table at 0x020EC3E0 pairs with the class,
or 1101 for a class without a pair, within 2 frames; and for one trainer, that it ends 10 frames after 229 and
the battle's music starts 6 later, the field's staying in its player.
Interpreter, about 5 min. usage: run.sh tools/harness/audio_sight_music.py ROM"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_battle_music import CLASS, CLASSES, GIFT, MUSIC, Bed, firsts  # noqa: E402
from audio_play import playing  # noqa: E402
from script_commands import words  # noqa: E402

TABLE, PAIRS, OTHER = 0x020EC3E0, 79, 1101
SEEN, SEEN_CLASS = 14, 7
WAIT, FRAMES = 60, 200


def run(bed: Bed, script: bytes, frames: int) -> tuple:
	"""(frame after the script began, the music playing) at each change, and 229's frame."""
	nds, began, rows, asked = bed.nds, [], [], []
	nds.load(str(bed.state))
	handler = sc.handler(nds, 73)

	def replace(a, n):
		if not began:
			began.append(nds.frame)
			nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

	battle = sc.handler(nds, 229)
	nds.hook("exec", handler, replace)
	nds.hook("exec", battle, lambda a, n: asked.append(nds.frame - began[0]))
	nds.hold("a")
	for k in range(frames):
		if k == 4:
			nds.hold()
		nds.run(1)
		on = [s for s, v in playing(nds) if s in MUSIC]
		if began and (not rows or rows[-1][1] != on):
			rows.append((nds.frame - began[0], on))
	nds.hook("exec", handler, None)
	nds.hook("exec", battle, None)
	return rows, asked[0] if asked else None


def main() -> int:
	bed = Bed(sys.argv[1])
	pairs = dict(struct.iter_unpack("<HH", bed.nds.read(TABLE, 4 * PAIRS)))
	failed = 0
	for number, trainer in sorted(firsts(Path(sys.argv[1]).read_bytes()).items()):
		want = pairs.get(number, OTHER)
		rows, _ = run(bed, words(234, trainer, 2), 20)
		ok = any(want in on and at <= 2 for at, on in rows)
		failed += not ok
		if not ok or len(sys.argv) > 2:
			print("ok  " if ok else "FAIL", f"class {number:#x}, trainer {trainer}: {want}, heard {rows}", flush=True)
	print("FAIL" if failed else "ok  ", "each class's music by the table")
	sight, battle, field = pairs[SEEN_CLASS], CLASSES.get(SEEN_CLASS, CLASS), 1004
	rows, asked = run(bed, GIFT + words(234, SEEN, 3, WAIT, 0x8004, 229, SEEN, 0, 2), FRAMES)
	start = next((at for at, on in rows if sight in on), None)
	end = next((at for at, on in rows if start is not None and at > start and sight not in on), None)
	then = next((at for at, on in rows if battle in on), None)
	ok = (None not in (start, end, then, asked) and 8 <= end - asked <= 12 and 4 <= then - end <= 8
		  and all(field in on for _, on in rows))
	print("ok  " if ok else "FAIL", f"trainer {SEEN}: 234, then 229 at {asked}: {rows}")
	return 1 if failed or not ok else 0


if __name__ == "__main__":
	sys.exit(main())
