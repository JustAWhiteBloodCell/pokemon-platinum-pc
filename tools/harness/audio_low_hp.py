#!/usr/bin/env python3
"""The low HP alarm of battles, sequence 1796 (docs/design/play-audio.md, The low HP alarm), from the state of
audio_battle_music.py: a script gives a level 100 Turtwig and starts a wild battle by 701, and the Turtwig's HP is held
in RAM from before its HP box comes out. An exec hook on the sequence start (0x02005748) and the sequence players give
the alarm's frames.
Checked: 10 pixels of the HP bar's 48 are silent, 9 and 1 HP are not; it starts again every 32 to 35 frames, 6 or 7
after the last frame its player plays; and with the enemy's HP held at 1 and A pressed, it ends within 10 frames of the
victory's music and stays off.
Interpreter, about 1 min. usage: run.sh tools/harness/audio_low_hp.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_battle_music import BATTLER_SIZE, BATTLERS, GIFT, HP, MOVES, PP, SURF, SURF_PP, WILD_WON, Bed  # noqa: E402
from audio_play import playing  # noqa: E402
from battle_force import battler  # noqa: E402
from script_commands import words  # noqa: E402

SEQUENCE, ALARM, BAR = 0x02005748, 1796, 48
FOE, FOE_LEVEL = 399, 5
FRAMES, WON_FRAMES = 1300, 3000


def pixels(hp: int, most: int) -> int:
	return hp * BAR // most


class Log:
	def __init__(self, bed: Bed, hp_of, frames: int, win=False):
		"""`hp_of(max)`: the HP the Turtwig is held at."""
		nds, done = bed.nds, []
		nds.load(str(bed.state))
		handler = sc.handler(nds, 73)

		def replace(a, n):
			if not done:
				done.append(nds.frame)
				nds.write(nds.u32(nds.register("r0") + 8) + 2, GIFT + words(701, FOE, FOE_LEVEL, 2))

		self.starts, self.on, self.victory, self.most, self.hp = [], [], None, 0, 0
		nds.hook("exec", handler, replace)
		nds.hook("exec", SEQUENCE,
				 lambda a, n: nds.register("r0") == ALARM and self.starts.append(nds.frame))
		nds.hold("a")
		nds.run(4)
		nds.hold()
		for k in range(frames):
			me = battler(nds, 0)
			if done and me["max_hp"]:
				self.most = me["max_hp"]
				self.hp = hp_of(self.most)
				nds.w16(BATTLERS + HP, self.hp)
			if win and me["max_hp"]:
				if battler(nds, 1)["hp"] > 1:
					nds.w16(BATTLERS + BATTLER_SIZE + HP, 1)
				nds.w16(BATTLERS + MOVES, SURF)
				nds.write(BATTLERS + PP, bytes([SURF_PP]))
				nds.hold(*(("a",) if k % 40 < 5 else ()))
			nds.run(1)
			on = {s for s, _ in playing(nds)}
			if ALARM in on:
				self.on.append(nds.frame)
			if WILD_WON in on and self.victory is None:
				self.victory = nds.frame
		nds.hook("exec", handler, None)
		nds.hook("exec", SEQUENCE, None)


def ceil_div(a: int, b: int) -> int:
	return -(-a // b)


def main() -> int:
	bed, failed = Bed(sys.argv[1]), False

	def claim(ok: bool, text: str) -> None:
		nonlocal failed
		failed = failed or not ok
		print("ok  " if ok else "FAIL", text, flush=True)

	quiet = Log(bed, lambda most: ceil_div(10 * most, BAR), FRAMES)
	claim(quiet.most > 0 and not quiet.starts, f"{quiet.hp} of {quiet.most}, {pixels(quiet.hp, quiet.most)} pixels: {quiet.starts}")
	red = Log(bed, lambda most: ceil_div(10 * most, BAR) - 1, FRAMES)
	apart = [b - a for a, b in zip(red.starts, red.starts[1:])]
	last = [max([f for f in red.on if f < b], default=0) for b in red.starts[1:]]
	silent = [b - a for a, b in zip(last, red.starts[1:])]
	claim(len(red.starts) > 2 and set(apart) <= set(range(31, 37)) and set(silent) <= set(range(5, 9)),
		  f"{red.hp} of {red.most}, {pixels(red.hp, red.most)} pixels: {len(red.starts)} starts, {apart[:6]} apart, "
		  f"{silent[:6]} after the last frame it plays")
	one = Log(bed, lambda most: 1, FRAMES)
	claim(len(one.starts) > 2, f"1 HP: {len(one.starts)} starts")
	won = Log(bed, lambda most: 1, WON_FRAMES, win=True)
	claim(won.victory is not None and won.starts and max(won.on) <= won.victory + 10,
		  f"the victory at {won.victory}, the alarm's last frame {max(won.on, default=None)}, starts {len(won.starts)}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
