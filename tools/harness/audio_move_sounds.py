#!/usr/bin/env python3
"""When a move's animation plays its sounds (docs/re/move-animations.md, Time and sound). The player's Turtwig uses the
move in a wild battle (its first move is written over), the target's HP held so the battle goes on. Exec hooks on the
two routines that start a sequence (0x02005748; 0x02005728 with a pan) log the calls from the animations' code by
frame, and a player's sequence shows where one ends.
Checked, by the script of each move read here: every start's frame, counted from the first, and its sequence; a
sequence stopped by 44 ends there. In moves 6 and 41 the pan that 24 moves, by the calls of its routine (0x02005818,
r0): the step, twice the step and so on, 6 frames apart. Not seen: the first pan of a sound. Only moves whose script runs straight, with no wait for a task after its first sound.
Interpreter, about 1 min for the state and 20 s a move.
usage: run.sh tools/harness/audio_move_sounds.py ROM [MOVE...]   (default: 6 17 52 61 75 158)
       run.sh tools/harness/audio_move_sounds.py ROM list        the moves it can check"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "re")]
from audio_play import playing  # noqa: E402
from battle_force import BATTLER_SIZE, BATTLERS, ENEMY, STATES, WILD_SEED, battler, step  # noqa: E402
from check_move_animation import BLOCK, LIST, LONG_LIST, OPERANDS  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

DEFAULT = (6, 17, 52, 61, 75, 158)
ANIMATIONS = range(0x0221FC20, 0x02238800)  # the code of the moves' animations, in its overlay
START, START_PANNED, SET_PAN = 0x02005748, 0x02005728, 0x02005818
SWEEPS, SWEEP_EVERY = {6: 4, 41: 8}, 6  # the step of 24 by move, and the frames between its moves
MOVE_MENU, HITS = 1501, (1788, 1789, 1790)
WAIT, REPEAT, REPEAT_END, END = 0, 2, 3, 4
PLAY, PLAY_PANNED, SWEPT, AGAIN, LATER, STOP = 5, 22, 24, 25, 26, 44
SOUNDS = (PLAY, PLAY_PANNED, SWEPT, AGAIN, LATER, STOP)
TASK_WAITS, FLOW = (1, 20, 65, 66), (10, 11, 13, 14, 15, 64, 70, 71, 72)
SLACK = 1  # frames: the script's tick is two


def expected(words: list) -> list | None:
	"""(frame, kind, sequence) of each start and stop, or None for a script this cannot time."""
	at, frame, out, loop = 0, 0, [], None
	while True:
		command = words[at]
		if command == BLOCK:
			at += 2 + words[at + 1]
			continue
		if command in FLOW or (out and command in TASK_WAITS):
			return None
		if command == LIST:
			size = 2 + words[at + 2]
		elif command == LONG_LIST:
			size = 9 + words[at + 9]
		else:
			size = OPERANDS[command]
		a = words[at + 1:at + 1 + size]
		at += 1 + len(a)
		if command == END:
			out.sort(key=lambda o: o[0])
			return [(o[0] - out[0][0], *o[1:]) for o in out] if out else None
		if command == WAIT:
			frame += 2 * (a[0] + 2)
		elif command == REPEAT:
			loop = [at, a[0]]
		elif command == REPEAT_END and loop:
			loop[1] -= 1
			if loop[1] > 0:
				at = loop[0]
		elif command in (PLAY, PLAY_PANNED, SWEPT):
			out.append((frame, "start", a[0]))
		elif command == AGAIN:
			out += [(frame + 2 * (1 + k * (a[2] + 1)), "start", a[0]) for k in range(a[3])]
		elif command == LATER:
			out.append((frame + 2 * (a[2] + 1), "start", a[0]))
		elif command == STOP:
			out.append((frame, "stop", a[0]))


def make_state(nds: Nds) -> str:
	"""A battle of the grass at its move menu."""
	path = str(STATES / "auto" / "move-sounds.dst")
	nds.load(STATES / "grass-jit.dst")
	step(nds)
	nds.pin_rng(WILD_SEED)
	step(nds)
	for _ in range(2000):
		if battler(nds, ENEMY)["species"] == 396 and battler(nds, ENEMY)["hp"] > 1:
			break
		nds.run(1)
	for k in range(400):
		nds.hold(*(("a",) if k % 40 < 6 else ()))
		nds.run(1)
		if MOVE_MENU in [s for s, _ in playing(nds)]:
			break
	nds.hold()
	nds.save(path)
	return path


def heard(nds: Nds, state: str, move: int) -> list:
	nds.load(state)
	starts, ends, hit = [], [], []

	def called(a, n):
		if nds.register("r14") in ANIMATIONS:
			starts.append((nds.frame, "start", nds.register("r0")))
		elif nds.register("r0") in HITS:
			hit.append(nds.frame)

	for routine in (START, START_PANNED):
		nds.hook("exec", routine, called)
	last: list = []
	for k in range(900):
		nds.w16(BATTLERS + 0x0C, move)
		nds.write(BATTLERS + 0x2C, bytes([5]))
		nds.w16(BATTLERS + BATTLER_SIZE + 0x4C, 14)
		nds.hold(*(("a",) if k % 40 < 6 and not starts else ()))
		nds.run(1)
		now = [s for s, _ in playing(nds)]
		ends += [(nds.frame, "stop", s) for s in last if s not in now]
		last = now
		if hit:
			break
	for routine in (START, START_PANNED):
		nds.hook("exec", routine, None)
	if not starts:
		return []
	first = starts[0][0]
	return [(f - first, *rest) for f, *rest in starts + ends if f >= first]


def sweeps(nds: Nds, state: str, move: int) -> bool:
	"""Whether the pan's calls climb by the step from 0, SWEEP_EVERY frames apart."""
	calls = []
	nds.hook("exec", SET_PAN, lambda a, n: calls.append((nds.frame, nds.register("r0"))))
	heard(nds, state, move)
	nds.hook("exec", SET_PAN, None)
	step = SWEEPS[move]
	follows = all(b == (a[0] + SWEEP_EVERY, a[1] + step) or b[1] == step for a, b in zip(calls, calls[1:]))
	print("ok  " if len(calls) > 1 and calls[0][1] == step and follows else "FAIL", f"move {move}'s pan: {calls}")
	return len(calls) > 1 and calls[0][1] == step and follows


def agrees(want: list, got: list) -> bool:
	if sum(w[1] == "start" for w in want) != sum(g[1] == "start" for g in got):
		return False
	return all(any(g[1:] == w[1:] and abs(g[0] - w[0]) <= SLACK for g in got) for w in want)


def main() -> int:
	rom = Rom(Path(sys.argv[1]).read_bytes())
	archive = Narc(rom.file({p: i for i, p in rom.names.items()}["wazaeffect/we.arc"]))
	scripts = {}
	for m in range(1, archive.count):
		data = archive.member(m)
		scripts[m] = expected(list(struct.unpack(f"<{len(data) // 4}I", data))) if data else None
	if sys.argv[2:] == ["list"]:
		print(*(m for m, s in scripts.items() if s and len(s) > 1))
		return 0
	nds = Nds(sys.argv[1], jit=False)
	state = make_state(nds)
	failed = 0
	for move in [int(m, 0) for m in sys.argv[2:]] or DEFAULT:
		want = scripts[move]
		if want is None:
			print(f"skip move {move}: its script's time is not all in the script")
			continue
		got = heard(nds, state, move)
		ok = agrees(want, got)
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} move {move}: {len(want)} starts and stops" + ("" if ok else f"\n  script {want}\n  game   {got}"),
			  flush=True)
	if not sys.argv[2:]:
		failed += sum(not sweeps(nds, state, move) for move in SWEEPS)
	return failed


if __name__ == "__main__":
	sys.exit(main())
