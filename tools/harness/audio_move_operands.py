#!/usr/bin/env python3
"""How many operand words commands 73 and 79 of a move's animation take (docs/re/move-animations.md, Commands).
The player's Turtwig uses the move in a wild battle (audio_move_sounds.py's state). The script is found in memory, then
the move is used again with read hooks on it. A command word is read at one place in the code, an operand elsewhere: so
the words the game fetches as commands are known. After 73 or 79 the next one fetched must be the 9th word on, not the
3rd, and the eight between are read in the same frame.
Interpreter, about 1 min for the state and 1 min a move. Prints numbers of moves and words only.
usage: run.sh tools/harness/audio_move_operands.py ROM [MOVE...]   (default: 57, with a 73 and two 79s, and 137, with a 73)"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "re")]
from audio_move_sounds import ANIMATIONS, make_state  # noqa: E402
from battle_force import BATTLER_SIZE, BATTLERS  # noqa: E402
from check_move_animation import walk  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

UNDER_TEST, OPERANDS = (73, 79), 8
MAIN, MAIN_SIZE = 0x02000000, 0x400000
FRAMES, PRESSED = 900, 700  # frames a move, and those with A pressed now and then


def use(nds: Nds, move: int, done) -> None:
	for k in range(FRAMES):
		nds.w16(BATTLERS + 0x0C, move)
		nds.write(BATTLERS + 0x2C, bytes([5]))
		nds.w16(BATTLERS + BATTLER_SIZE + 0x4C, 14)
		nds.hold(*(("a",) if k % 40 < 6 and k < PRESSED else ()))
		nds.run(1)
		if done():
			return


def check(nds: Nds, state: str, move: int, script: bytes) -> bool | None:
	words = struct.unpack(f"<{len(script) // 4}I", script)
	places = [p for p in sorted(walk(words)[0]) if words[p] in UNDER_TEST]
	nds.load(state)
	found = []

	def look() -> bool:
		at = nds.read(MAIN, MAIN_SIZE).find(script)
		if at >= 0:
			found.append(MAIN + at)
		return at >= 0

	use(nds, move, look)
	if not found:
		print(f"FAIL move {move}: its script is not in memory")
		return False
	reads: list = []   # (word, frame, the reader), by the animations' code: the memory held other things before
	nds.load(state)
	base = found[0]

	def was_read(a, n):
		if nds.register("r15") in ANIMATIONS:
			reads.append(((a - base) // 4, nds.frame, nds.register("r15")))

	nds.hook("read", base, was_read, size=len(script))
	use(nds, move, lambda: False)
	nds.hook("read", base, None, size=len(script))
	fetch = next((pc for w, _, pc in reads if w == 0), None)
	fetched = [(w, f) for w, f, pc in reads if pc == fetch]
	ok = bool(fetched)
	met = 0
	for p in places:
		at = next((k for k, (w, _) in enumerate(fetched) if w == p), None)
		if at is None or at + 1 == len(fetched):
			continue
		met += 1
		after, now = fetched[at + 1][0] - p, fetched[at][1]
		same = all(any(w == p + k and f == now and pc != fetch for w, f, pc in reads) for k in range(1, OPERANDS + 1))
		ok &= after == OPERANDS + 1 and same
		print(f"  move {move}, command {words[p]} at word {p}: the next command {after} words on, "
		      f"{'all eight between read in its frame' if same else 'the eight between not all read in its frame'}")
	print(f"{'ok  ' if ok and met else 'FAIL'} move {move}: {met} of its {len(places)} commands 73 and 79 met", flush=True)
	return ok and met > 0


def main() -> int:
	rom = Rom(Path(sys.argv[1]).read_bytes())
	archive = Narc(rom.file({p: i for i, p in rom.names.items()}["wazaeffect/we.arc"]))
	nds = Nds(sys.argv[1], jit=False)
	state = make_state(nds)
	return sum(not check(nds, state, m, archive.member(m)) for m in [int(a) for a in sys.argv[2:]] or (57, 137))


if __name__ == "__main__":
	sys.exit(main())
