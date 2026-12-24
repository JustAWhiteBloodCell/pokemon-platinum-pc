#!/usr/bin/env python3
"""How long the waits for pictures in a move's animation last (docs/re/move-animations.md, The waits). The player's
Turtwig uses the move in a wild battle (audio_move_sounds.py's state), with read hooks on the move's script in memory
as in audio_move_operands.py: each command word fetched gives the frame it ran on. Printed for each move: every command
that holds the script longer than command 0's own waits explain, as (word, command, frames), and the starts of
sequences after the first by the same count.
Checked against WAITS, the lengths the engine has: every wait of 1, 20 and 53 before the move's last sound is as long
as it says, or 0.
Interpreter, about 3 min for the six, 5 min with `foe`.
usage: run.sh tools/harness/audio_move_waits.py ROM [foe] [MOVE...]   (default: the moves in WAITS; foe: the foe uses it)"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "re")]
from audio_move_operands import FRAMES, MAIN, MAIN_SIZE, PRESSED  # noqa: E402
from audio_move_sounds import ANIMATIONS, PLAY, PLAY_PANNED, SLACK, SOUNDS, SWEPT, make_state  # noqa: E402
from battle_force import BATTLER_SIZE, BATTLERS  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

WAIT, END, PICTURE_WAITS = 0, 4, (1, 20, 53)
LOOKS = 20  # frames the script is looked for once it is there
# move: {word: frames} of the waits before its last sound, as src/formats/move_animation.cpp has them (kHeld)
WAITS = {184: {11: 26}, 207: {30: 22}, 232: {30: 75}, 259: {58: 40}, 269: {98: 123}, 288: {11: 26}}
SPLASH, SLOTS = 150, 4


def use(nds: Nds, move: int, foe: bool, done) -> None:
	"""The player's Turtwig uses the move, or Splash and the foe the move."""
	for k in range(FRAMES * (1 + foe)):
		nds.w16(BATTLERS + 0x0C, SPLASH if foe else move)
		nds.write(BATTLERS + 0x2C, bytes([5]))
		if foe:
			for slot in range(SLOTS):
				nds.w16(BATTLERS + BATTLER_SIZE + 0x0C + 2 * slot, move)
			nds.write(BATTLERS + BATTLER_SIZE + 0x2C, bytes([5] * SLOTS))
			nds.w16(BATTLERS + 0x4C, 20)
		nds.w16(BATTLERS + BATTLER_SIZE + 0x4C, 14)
		nds.hold(*(("a",) if k % 40 < 6 and k < PRESSED else ()))
		nds.run(1)
		if done():
			return


def fetched(nds: Nds, state: str, move: int, foe: bool, script: bytes) -> list[tuple[int, int]]:
	"""(word, frame) of each command word as the script runs."""
	nds.load(state)
	places = set()

	def look() -> bool:
		# The script may be loaded in one place and run from another.
		memory, at = nds.read(MAIN, MAIN_SIZE), -1
		while (at := memory.find(script, at + 1)) >= 0:
			places.add(MAIN + at)
		if places:
			looked.append(nds.frame)
		return len(looked) > LOOKS

	looked: list = []
	use(nds, move, foe, look)
	for base in sorted(places):
		reads: list = []
		nds.load(state)

		def was_read(a, n, base=base, reads=reads):
			# The other side's script may have been in the same place.
			if nds.register("r15") in ANIMATIONS and (reads or a == base and nds.read(base, len(script)) == script):
				reads.append(((a - base) // 4, nds.frame, nds.register("r15")))

		nds.hook("read", base, was_read, size=len(script))
		use(nds, move, foe, lambda: False)
		nds.hook("read", base, None, size=len(script))
		fetch = next((pc for w, _, pc in reads if w == 0), None)
		if fetch is not None:
			return [(w, f) for w, f, pc in reads if pc == fetch]
	return []


def main() -> int:
	rom = Rom(Path(sys.argv[1]).read_bytes())
	archive = Narc(rom.file({p: i for i, p in rom.names.items()}["wazaeffect/we.arc"]))
	nds = Nds(sys.argv[1], jit=False)
	state = make_state(nds)
	failed = 0
	foe = "foe" in sys.argv[2:]
	for move in [int(a) for a in sys.argv[2:] if a != "foe"] or WAITS:
		script = archive.member(move)
		words = struct.unpack(f"<{len(script) // 4}I", script)
		run = fetched(nds, state, move, foe, script)
		# A wait that holds is fetched again each tick: its first fetch counts.
		run = [r for k, r in enumerate(run) if k == 0 or run[k - 1][0] != r[0]]
		ends = next((k for k, (w, _) in enumerate(run) if words[w] == END), len(run))
		run = run[:ends + 1]
		holds, starts, first = [], [], None
		for (w, f), (_, after) in zip(run, run[1:]):
			own = 2 * (words[w + 1] + 2) if words[w] == WAIT else 0
			if abs(after - f - own) > SLACK:
				holds.append((w, words[w], after - f - own))
			if words[w] in (PLAY, PLAY_PANNED, SWEPT):
				first = f if first is None else first
				starts.append((words[w + 1], f - first))
		heard = max((k for k, (w, _) in enumerate(run) if words[w] in SOUNDS), default=0)
		before = {w for w, _ in run[:heard]}
		got = {w: n for w, c, n in holds if c in PICTURE_WAITS and w in before}
		want = WAITS.get(move, {})
		ok = bool(run) and got.keys() == want.keys() and all(abs(got[w] - n) <= SLACK for w, n in want.items())
		failed += not ok
		print(f"\n{'ok  ' if ok else 'FAIL'} move {move}: {len(run)} commands, held by {holds}, starts {starts}", flush=True)
	return failed


if __name__ == "__main__":
	sys.exit(main())
