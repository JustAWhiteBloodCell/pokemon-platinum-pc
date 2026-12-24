#!/usr/bin/env python3
"""When a victory's music starts (docs/design/play-audio.md, The battles' music): battles won as
audio_battle_music.py wins them, a wild one and a trainer's, and a wild Pokémon
caught by a Master Ball in the state of view_battle_throw.py. Each battle line fetched (0x0200B1EC, bank 368) and each
sequence started (0x02005748) are logged with their frame.
Checked: the music starts after the line of the foe's faint (31 or 32) and its closing (1500), before any other line; with
experience to give (a level 20 Pokémon), its line (1) comes after a wild Pokémon's music and before a trainer's;
and for the catch, within 6 frames of its line (867).
Interpreter, about 7 min. usage: run.sh tools/harness/audio_victory.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_battle_music import BATTLER_SIZE, BATTLERS, ENEMY, GIFT, HP, MOVES, PP, SURF, SURF_PP, Bed  # noqa: E402
from audio_play import playing  # noqa: E402
from battle_force import battler  # noqa: E402
from battle_turns import BAG_BUTTON, BALL_AT, BALL_POCKET, BALLS, USE_BUTTON  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SEQUENCE, FETCH = 0x02005748, 0x0200B1EC
WON, CAUGHT = (1127, 1128), 1127
MASTER = 1
AROUND = 4
LOW_GIFT = words(150, 387, 20, 0, 0x800D)
FAINTED, GAINED, CATCH_LINE, CLOSED = (31, 32), 1, 867, 1500


class Log:
	def __init__(self, nds: Nds):
		self.nds, self.events = nds, []

	def __enter__(self):
		self.nds.hook("exec", FETCH, lambda a, n: self.events.append(
			(self.nds.frame, "line", self.nds.register("r1"))))
		self.nds.hook("exec", SEQUENCE, lambda a, n: self.events.append(
			(self.nds.frame, "sound", self.nds.register("r0"))))
		return self

	def __exit__(self, *_):
		self.nds.hook("exec", FETCH, None)
		self.nds.hook("exec", SEQUENCE, None)

	def look(self) -> None:
		"""Logs the victory's music on the first frame its player has it."""
		if not self.heard():
			self.events += [(self.nds.frame, "music", s) for s, _ in playing(self.nds) if s in WON]

	def heard(self):
		return next((k for k, e in enumerate(self.events) if e[1] == "music"), None)

	def around(self) -> list:
		at = self.heard()
		if at is None:
			return []
		zero = self.events[at][0]
		return [(f - zero, kind, n) for f, kind, n in self.events[max(0, at - 2 * AROUND):at + 2 * AROUND]]


def won(bed: Bed, script: bytes, frames: int) -> list:
	nds, done = bed.nds, []
	nds.load(str(bed.state))
	handler = sc.handler(nds, 73)

	def replace(a, n):
		if not done:
			done.append(nds.frame)
			nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

	nds.hook("exec", handler, replace)
	with Log(nds) as log:
		for k in range(frames):
			if battler(nds, 0)["max_hp"]:
				if battler(nds, ENEMY)["hp"] > 1:
					nds.w16(BATTLERS + BATTLER_SIZE + HP, 1)
				nds.w16(BATTLERS + MOVES, SURF)
				nds.write(BATTLERS + PP, bytes([SURF_PP]))
				nds.w16(BATTLERS + HP, battler(nds, 0)["max_hp"])
			nds.hold(*(("a",) if k % 40 < 4 else ()))
			nds.run(1)
			log.look()
			if log.heard() and nds.frame - log.events[log.heard()][0] > 300:
				break
	nds.hook("exec", handler, None)
	return log.around()


def caught(nds: Nds) -> list:
	nds.load(str(ROOT / ".harness" / "states" / BALLS))
	nds.run(120)
	with Log(nds) as log:
		for x, y in (BAG_BUTTON, BALL_POCKET, BALL_AT[MASTER], USE_BUTTON):
			nds.touch(x, y)
			nds.run(8)
			nds.touch(None)
			nds.run(60)
		for _ in range(1500):
			nds.run(1)
			log.look()
	return log.around()


def after_faint(log: list) -> bool:
	before = [(kind, n) for at, kind, n in log if at < 0]
	return len(before) > 1 and before[-1] == ("sound", CLOSED) and before[-2][0] == "line" and before[-2][1] in FAINTED


def lines(log: list, after: bool) -> list:
	return [n for at, kind, n in log if kind == "line" and (at >= 0) == after]


def then_gain(log: list) -> bool:
	return after_faint(log) and lines(log, True)[:1] == [GAINED]


def after_gain(log: list) -> bool:
	return lines(log, False)[-2:-1] in ([n] for n in FAINTED) and lines(log, False)[-1] == GAINED


def by_catch_line(log: list) -> bool:
	return any(kind == "line" and n == CATCH_LINE and abs(at) <= 6 for at, kind, n in log)


def main() -> int:
	bed, failed = Bed(sys.argv[1]), False
	for name, log, holds in (("a wild Pokémon", won(bed, GIFT + words(701, 399, 5, 2), 4000), after_faint),
							 ("trainer 14", won(bed, GIFT + words(229, 14, 0, 2), 6000), after_faint),
							 ("a wild Pokémon, experience", won(bed, LOW_GIFT + words(701, 396, 5, 2), 4000), then_gain),
							 ("trainer 1, experience", won(bed, LOW_GIFT + words(229, 1, 0, 2), 6000), after_gain),
							 ("trainer 15's double battle, experience",
							  won(bed, LOW_GIFT * 2 + words(229, 15, 0, 2), 9000), after_gain),
							 ("a catch", caught(bed.nds), by_catch_line)):
		ok = holds(log)
		failed = failed or not ok
		print(f"\n{'ok  ' if ok else 'FAIL'} {name}: {log}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
