#!/usr/bin/env python3
"""Which way command 13 of a move's animation goes (docs/re/move-animations.md, Flow). A move of two turns is used by
the player's Turtwig, then by the wild Starly, in a wild battle whose HP are held. Exec hooks on the routines that start
a sequence (0x02005748; 0x02005728 with a pan) log the calls from the animations' code.
Checked: the turn the user goes away plays the sequences of 13's first way, and the turn it strikes those of its
second, whichever side it is on; the first turn's one line of its own, with no "used" line (docs/design/battle-view.md,
Two-turn moves). Then a Tackle that misses: its line, the miss's, and no sequence. The other battler uses Splash; its
sequence and lines are left out.
Interpreter, about 1 min for the state and 1 min a move and side.
usage: run.sh tools/harness/audio_two_turns.py ROM [MOVE...]   (default: 13 19 76 91 130 143 291 340 467)"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "re")]
from audio_move_sounds import AGAIN, ANIMATIONS, END, LATER, PLAY, PLAY_PANNED, START, START_PANNED, SWEPT, make_state  # noqa: E402
from battle_force import BATTLER_SIZE, BATTLERS, STATES  # noqa: E402
from check_move_animation import BLOCK, LIST, LONG_LIST, OPERANDS  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

FETCH = 0x0200B1EC  # reads a message: the entry in r1
# Lines of bank 368 by move, the player's form; the wild foe's is the next.
LEAVING = {13: 211, 19: 223, 76: 214, 91: 226, 130: 217, 143: 220, 291: 229, 340: 232, 467: 1082}
# Skull Bash's sound comes twice though the script has it once, and then its Defence rises.
MORE = {130: [1927, 2059]}
TACKLE, MISSED = 33, 12
DEFAULT = (13, 19, 76, 91, 130, 143, 291, 340, 467)
SPLASH, BY_TURN = 150, 13
SPLASHES = 1826  # the one sequence its script plays
MOVES, STAGES, TYPES, PP, HP = 0x0C, 0x18, 0x24, 0x2C, 0x4C
DEFENCE = 2
WATER = 11  # a type every move here hits


def ways(words: list) -> list[list]:
	"""The sequences a script starts by 13's two ways."""
	out = []
	for way in (0, 1):
		at, sounds = 0, []
		while words[at] != END:
			command = words[at]
			if command == BY_TURN:
				at += 1 + way + words[at + 1 + way]
				continue
			size = (1 + words[at + 1] if command == BLOCK else 2 + words[at + 2] if command == LIST else
			        9 + words[at + 9] if command == LONG_LIST else OPERANDS[command])
			a = words[at + 1:at + 1 + size]
			if command in (PLAY, PLAY_PANNED, SWEPT, LATER, AGAIN):
				sounds += [a[0]] * (a[3] if command == AGAIN else 1)
			at += 1 + size
		out.append(sounds)
	return out


def heard(nds: Nds, state: str, move: int, user: int, count: int, stages: int = 12) -> tuple[list, list]:
	"""The first `count` starts (frame, sequence) that the user's move makes, and the entries read by frame; for a count
	of 0, up to the miss's line."""
	nds.load(state)
	log: list = []
	read: list = []

	def called(_a, _n):
		if nds.register("r14") in ANIMATIONS and nds.register("r0") != SPLASHES:
			log.append((nds.frame, nds.register("r0")))

	for routine in (START, START_PANNED):
		nds.hook("exec", routine, called)
	nds.hook("exec", FETCH, lambda _a, _n: read.append((nds.frame, nds.register("r1"))))
	for who in (0, 1):
		b = BATTLERS + BATTLER_SIZE * who
		nds.write(b + MOVES, struct.pack("<4H", move if who == user else SPLASH, 0, 0, 0))
		nds.write(b + PP, bytes([10, 0, 0, 0]))
		# Defence at 0, which Skull Bash's charge raises.
		nds.write(b + STAGES, bytes([stages if who == user and k != DEFENCE else 6 for k in range(8)]))  # 12: the user does not miss; 0: it may
		nds.write(b + TYPES, bytes([WATER, WATER]))
	for k in range(3000):
		for who in (0, 1):
			nds.w16(BATTLERS + BATTLER_SIZE * who + HP, 14)
		nds.hold(*(("a",) if k % 40 < 6 else ()))
		nds.run(1)
		if count and len(log) >= count or not count and MISSED + user in [e for _, e in read]:
			break
	nds.hold()
	for routine in (START, START_PANNED, FETCH):
		nds.hook("exec", routine, None)
	return log, read


def main() -> int:
	rom = Rom(Path(sys.argv[1]).read_bytes())
	archive = Narc(rom.file({p: i for i, p in rom.names.items()}["wazaeffect/we.arc"]))
	nds = Nds(sys.argv[1], jit=False)
	state = make_state(nds)
	failed = 0
	for move in [int(m, 0) for m in sys.argv[2:]] or DEFAULT:
		data = archive.member(move)
		away, strike = ways(list(struct.unpack(f"<{len(data) // 4}I", data)))
		more = MORE.get(move, [])
		for user in (0, 1):
			got, read = heard(nds, state, move, user, len(away) + len(more) + len(strike))
			lines = [e for _, e in read if e in (LEAVING.get(move, 0) + user, 3 * move + user)]
			ok = [s for _, s in got] == away + more + strike and (move not in LEAVING or lines == [LEAVING[move] + user, 3 * move + user])
			failed += not ok
			between = got[len(away) + len(more)][0] - got[len(away) + len(more) - 1][0] if ok and away and strike else 0
			# the frames from its last sound as it goes away to its line, and the lines read after that one before the strike
			left = [f for f, e in read if e == LEAVING.get(move, 0) + user]
			to_line = left[0] - got[len(away) - 1][0] if ok and away and left else 0
			after = sorted({e for f, e in read if left and left[0] < f < [g for g, x in read if x == 3 * move + user][0]}) if ok else []
			print(f"{'ok  ' if ok else 'FAIL'} move {move} by {('the player', 'the foe')[user]}: {len(away)} sounds as it goes away, "
			      f"{len(strike)} as it strikes, {between} frames between, {to_line} to its line, then {after}" + ("" if ok else f"\n  script {away} {strike}\n  game   {got}\n  lines  {lines}"), flush=True)
	if not sys.argv[2:]:
		got, read = heard(nds, state, TACKLE, 0, 0, stages=0)
		used = [f for f, e in read if e == 3 * TACKLE]
		missed = [f for f, e in read if e == MISSED]
		ok = bool(used and missed) and not [f for f, _ in got if f > used[-1]]
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} Tackle missing: no sequence, the miss's line {missed[0] - used[-1] if ok else 0} frames after its own")
	nds.close()
	return failed != 0


if __name__ == "__main__":
	sys.exit(main())
