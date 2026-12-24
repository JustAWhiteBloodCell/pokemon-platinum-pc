#!/usr/bin/env python3
"""When a trainer speaks inside a battle (docs/design/battle-view.md, Trainers' lines): single battles begun by 229 in
audio_battle_music.py's state, the player's level 100 Pokémon using Splash or Dragon Rage (40 HP) and the foe Splash,
the foe's HP set as the player picks its move. The routine that reads a trainer's line (0x020792F8: trainer, kind) is
hooked; the trainer's bag items are cleared. Checked: the kinds read at each turn's end, by case; and the lines after
a win, with no key pressed: the one that says who is beaten, the trainers' own, the prize's; and the trainers' lines
before the win, none in a double battle where the same trainer alone says one; and how long a
beaten trainer's line stays, with a key and without.
Interpreter, about 15 min for all. usage: run.sh tools/harness/view_battle_lines.py ROM [CASE...]"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_battle_music import (BATTLER_SIZE, BATTLERS, CLASS_WON, CLASSES_WON, ENEMY, GIFT, HP, MOVES, PP, SURF,  # noqa: E402
                                Bed)
from audio_play import playing  # noqa: E402
from battle_turns import AI_FLAGS_AT, TRAINER_ITEMS  # noqa: E402
from battle_force import MOVE_IDS, MOVE_SLOTS, battler  # noqa: E402
from script_commands import TRAINER_TEXT, words  # noqa: E402

FETCH = 0x0200B1EC
MENU, PICK = 921, 929  # entries of bank 368 read as the commands open, and as the moves do
SPLASH, RAGE, TACKLE, DOUBLE_KICK = 150, 82, 33, 24
MAX_HP = 0x50
FULL_PP = 20
FOE = BATTLERS + BATTLER_SIZE * ENEMY
KILL, HIT = (RAGE, 10), (RAGE, 100)
IDLE = (SPLASH, None)
HIT_FIRST, HALF, LAST, LAST_HALF = 13, 14, 15, 16
# Per case: the trainer, each turn's (the player's move, the foe's HP of 100 before it, the foe's move if not Splash),
# and the kinds shown at each turn's end.
CASES = {
	"hit": (850, [IDLE, HIT, HIT, IDLE], [[], [HIT_FIRST], [], []]),
	"player hit": (850, [IDLE, (SPLASH, None, TACKLE), HIT, IDLE], [[], [HIT_FIRST], [], []]),
	"both hit": (850, [(RAGE, 100, TACKLE), IDLE, HIT, IDLE], [[], [], [], []]),
	"two hits": (850, [(DOUBLE_KICK, 900), IDLE, (RAGE, 900), IDLE], [[HALF], [], [], []]),
	"half": (850, [HIT, (RAGE, 91), (RAGE, 90), (RAGE, 90), IDLE], [[HIT_FIRST], [], [HALF], [], []]),
	"both": (850, [(RAGE, 80), IDLE, IDLE], [[HIT_FIRST], [HALF], []]),
	"unhit half": (850, [(SPLASH, 50), HIT, IDLE], [[HALF], [HIT_FIRST], []]),
	"first hit faints": (320, [KILL, IDLE, HIT, IDLE], [[], [], [HIT_FIRST], []]),
	"next foe hit": (320, [HIT, KILL, IDLE, HIT, IDLE], [[HIT_FIRST], [], [], [], []]),
	"last": (246, [KILL, KILL, IDLE, (RAGE, 91), (RAGE, 90), IDLE], [[], [LAST], [], [], [LAST_HALF], []]),
	"last hurt": (320, [KILL, KILL, KILL, (RAGE, 60), IDLE, IDLE], [[], [], [LAST], [HIT_FIRST], [LAST_HALF], []]),
	"no line for last": (261, [KILL, KILL, KILL, KILL, HIT, (RAGE, 60), IDLE], [[], [], [], [], [], [LAST_HALF], []]),
}


BEATEN, BEATEN_DOUBLE, PRIZE = 839, 953, 33  # entries of bank 368
# The trainers beaten, the battlers of a side, and what is read once the victory's music has started; then the
# trainers' lines before it.
WINS = {
	"beaten": ((1, 0), 1, [BEATEN, (1, 1), PRIZE], []),
	"leader": ((246, 0), 1, [BEATEN, (246, 1), PRIZE], [(246, LAST)]),
	"leader in a double": ((246, 14), 2, [BEATEN_DOUBLE, (246, 1), (14, 1), PRIZE], []),
	"beaten double": ((15, 0), 2, [BEATEN, (15, 4), (15, 8), PRIZE], []),
	"beaten two": ((1, 2), 2, [BEATEN_DOUBLE, (1, 1), (2, 1), PRIZE], []),
}
# The trainer beaten, when A is pressed (frames from the victory's music) and the frames from their line's reading to the
# prize's: the letters are 4 frames each, a page's wait 104 and the last page's 54.
TIMES = {
	"one page": (1, None, 157),
	"one page, a key in its wait": (1, 318, 113),
	"two pages": (288, None, 311),
	"two pages, a key in the first's wait": (288, 300, 275),
	"four pages": (320, None, 975),
}
NEAR = 3


def beaten(bed: Bed, trainers: tuple, each: int, press: int | None = None) -> tuple:
	"""Wins against `trainers` and returns what is read after the victory's music starts, no key pressed: lines of
	bank 368, and trainers' lines as (trainer, kind); and the trainers' lines read before it. A is pressed
	for 4 frames from `press`, counted from the music's start."""
	nds, started, read, music = bed.nds, [], [], None
	nds.load(str(bed.state))
	script = GIFT * each + words(229, *trainers, 2)

	def replace(a, n):
		if not started:
			started.append(nds.frame)
			nds.write(nds.u32(nds.register("r0") + 8) + 2, script)
	handler = sc.handler(nds, 73)
	nds.hook("exec", handler, replace)
	nds.hook("exec", FETCH, lambda a, n: read.append((nds.frame, nds.register("r1"))))
	nds.hook("exec", TRAINER_TEXT, lambda a, n: read.append((nds.frame, (nds.register("r0"), nds.register("r1")))))
	for k in range(12000):
		if music is None and battler(nds, 0)["max_hp"]:
			for own in range(0, 2 * each, 2):
				at = BATTLERS + BATTLER_SIZE * own
				nds.w16(at + MOVES, SURF)
				nds.write(at + PP, bytes([FULL_PP]))
				nds.w16(at + HP, battler(nds, own)["max_hp"])
				if nds.u16(at + BATTLER_SIZE + HP) > 1:
					nds.w16(at + BATTLER_SIZE + HP, 1)
		if music is None and any(s in {CLASS_WON, *CLASSES_WON.values()} for s, _ in playing(nds)):
			music = nds.frame
		if music is not None and nds.frame > music + 1200:
			break
		pressed = k % 40 < 4 if music is None else press is not None and 0 <= nds.frame - music - press < 4
		nds.hold(*(("a",) if pressed else ()))
		nds.run(1)
	for hook in (handler, FETCH, TRAINER_TEXT):
		nds.hook("exec", hook, None)
	before = [what for f, what in read if isinstance(what, tuple) and (music is None or f < music)]
	return [(f - music, what) for f, what in read if music is not None and f >= music], before


class Battle:
	"""One case's run: which turn it is, and the kinds read, by the turn they followed."""
	def __init__(self, bed: Bed, trainer: int, turns: list):
		self.nds, self.turns, self.turn, self.shown = bed.nds, turns, -1, [[] for _ in turns]
		self.log, self.used, self.armed = [], True, False
		self.trainer, self.state = trainer, bed.state

	def fetched(self, entry: int) -> None:
		self.log.append((self.nds.frame, entry))
		if entry == MENU and self.used:
			self.turn, self.used, self.armed = self.turn + 1, False, False
		if entry == MENU:
			foe = battler(self.nds, ENEMY)
			self.log.append((self.nds.frame, (foe["species"], foe["hp"], foe["max_hp"])))
			self.nds.write(self.nds.u32(AI_FLAGS_AT[0]) + TRAINER_ITEMS, bytes(8))
		if entry == PICK and self.turn < len(self.turns):
			self.set(*self.turns[self.turn])

	def set(self, move: int, hp: int | None, foe: int = SPLASH) -> None:
		nds, self.armed = self.nds, True
		nds.w16(BATTLERS + MOVES, move)
		nds.write(BATTLERS + PP, bytes([FULL_PP]))
		nds.w16(BATTLERS + HP, battler(nds, 0)["max_hp"])
		if hp is not None:
			nds.w16(FOE + MAX_HP, max(hp, 100))
			nds.w16(FOE + HP, hp)
		nds.w16(FOE + MOVES, foe)
		nds.write(FOE + PP, bytes([FULL_PP]))
		nds.w16(MOVE_SLOTS + 2 * ENEMY, 0)
		nds.w16(MOVE_IDS + 2 * ENEMY, foe)

	def said(self, trainer: int, kind: int) -> None:
		self.log.append((self.nds.frame, ("kind", trainer, kind)))
		if 0 <= self.turn < len(self.turns):
			self.shown[self.turn].append(kind)

	def run(self) -> list:
		"""Plays the turns, pressing A. Returns the kinds by turn."""
		nds, started = self.nds, []
		nds.load(str(self.state))

		def replace(a, n):
			if not started:
				started.append(nds.frame)
				nds.write(nds.u32(nds.register("r0") + 8) + 2, GIFT + words(229, self.trainer, 0, 2))
		handler = sc.handler(nds, 73)
		nds.hook("exec", handler, replace)
		nds.hook("exec", FETCH, lambda a, n: self.fetched(nds.register("r1")))
		nds.hook("exec", TRAINER_TEXT, lambda a, n: self.said(nds.register("r0"), nds.register("r1")))
		nds.hold("a")
		nds.run(4)
		for k in range(4000):
			if self.turn >= len(self.turns):
				break
			if self.armed and 0 < battler(nds, 0)["pp"][0] < FULL_PP:
				self.used = True
			nds.hold(*(("a",) if k % 8 == 0 else ()))
			nds.run(5)
		nds.hold()
		for hook in (handler, FETCH, TRAINER_TEXT):
			nds.hook("exec", hook, None)
		return self.shown


def main() -> int:
	bed, failed = Bed(sys.argv[1]), False
	for name in sys.argv[2:] or (*CASES, *WINS, *TIMES):
		if name in TIMES:
			trainer, press, want = TIMES[name]
			at = {what: f for f, what in beaten(bed, (trainer, 0), 1, press)[0]}
			took = at.get(PRIZE, 0) - at.get((trainer, 1), 0)
			ok = abs(took - want) <= NEAR
			failed = failed or not ok
			print("ok  " if ok else "FAIL", f"{name}: {took} frames, expected {want}", flush=True)
			continue
		if name in WINS:
			trainers, each, want, inside = WINS[name]
			got, before = beaten(bed, trainers, each)
			ok = [what for _, what in got] == want and before == inside
			failed = failed or not ok
			print("ok  " if ok else "FAIL", f"{name}: {before}, then {got}, expected {inside}, then {want}", flush=True)
			continue
		trainer, turns, want = CASES[name]
		battle = Battle(bed, trainer, turns)
		got = battle.run()
		ok = battle.turn == len(turns) and got == want
		failed = failed or not ok
		print("ok  " if ok else "FAIL", f"{name}, trainer {trainer}: {got}, turn {battle.turn}, expected {want}", flush=True)
		if not ok:
			print("    ", [e for _, e in battle.log if isinstance(e, tuple)], flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
