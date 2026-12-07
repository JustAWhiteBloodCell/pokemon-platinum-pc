#!/usr/bin/env python3
"""Checks the player's animation counter (docs/design/play.md, "Which frame, when"), from grass-jit.dst (Route 201,
tile 115,854, facing right).

The player's billboard is at the word record + 0x108 + 4; its u16 at +0xB6 is the sequence (the facing, or 4 + the
facing running) and its 20.12 word at +0xB8 the frame, 16 a sequence, sequence s from 16 s. Claims checked:

- Walking, the frame rises 1 every 2 DS frames, 8 a step, wrapping within the sequence; a run uses sequence 4 + the
  facing at 1 every 2 DS frames, 4 a step, carrying the walk's place in the stride (frame 24 becomes 89); stopping a
  run goes back to the walk's sequence at its start; walking into the hedge north of the route moves nothing and the
  frame rises 1 every 4 DS frames.
- Turning from right to walk up or down, the frame is 4 of the new sequence, then 8.
- The foot is the counter's, not the tile's: facing down on the same tile, a walk from the frame as saved (24) shows
  the group's fourth picture forward first, and from frame 16 (0x8000 written while standing; the game moves it into
  the sequence) its second. Pictures matched as character_frames.py does.

Prints one line a claim and exits 1 if any differs. About 30 s. usage: run.sh tools/harness/character_cycle.py ROM
"""
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import character_frames as cf  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Rom  # noqa: E402

RECORD = cf.PLAYER - 0x28
BILLBOARD = RECORD + 0x108 + 4


def counter(nds, keys, frames, before=None, write=None):
	"""Per DS frame: (sequence, frame, tile x, tile z) while `keys` are held."""
	nds.load(cf.STATE)
	if before:
		nds.hold(before)
		nds.run(2)
		nds.hold()
		nds.run(30)
	board = nds.u32(BILLBOARD)
	if write is not None:
		nds.w32(board + 0xB8, write)
	rows = []
	nds.hold(*keys)
	for _ in range(frames):
		nds.run(1)
		rows.append((nds.u16(board + 0xB6), nds.u32(board + 0xB8) >> 12, nds.u32(cf.POS_X) >> 16, nds.u32(cf.POS_Z) >> 16))
	nds.hold()
	return rows


def changes(rows, at=1):
	"""Frames between changes of field `at`, from the first change."""
	when = [t for t in range(1, len(rows)) if rows[t][at] != rows[t - 1][at]]
	return [b - a for a, b in zip(when, when[1:])]


def feet(nds, sets, write):
	"""The first foot a walk down shows, facing down on the saved tile, as matched in the picture."""
	nds.load(cf.STATE)
	nds.hold("down")
	nds.run(2)
	nds.hold()
	nds.run(30)
	if write is not None:
		nds.w32(nds.u32(BILLBOARD) + 0xB8, write)
	nds.hold("down")
	shown = []
	for _ in range(24):
		nds.run(1, render=1)
		scores = {i: cf.match(nds.screens(), {5 + i: sets[5 + i]})[0] for i in range(4)}
		if max(scores[1], scores[3]) > max(scores[0], scores[2]) + cf.MARGIN:
			shown.append(1 if scores[1] > scores[3] + cf.MARGIN else 3 if scores[3] > scores[1] + cf.MARGIN else None)
	nds.hold()
	return next((s for s in shown if s is not None), None), nds.u32(cf.POS_X) >> 16, nds.u32(cf.POS_Z) >> 16


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	sets = cf.frames(Rom(Path(sys.argv[1]).read_bytes()))
	nds = Nds(sys.argv[1])
	failed = False

	def check(ok, line):
		nonlocal failed
		print(f"{line}: {'ok' if ok else 'differs'}", flush=True)
		failed |= not ok

	walk = counter(nds, ["down"], 40)
	check(walk[2][:2] == (1, 20) and walk[4][:2] == (1, 24) and set(changes(walk[8:])) == {2},
	      f"turn right to down: frames {walk[2][1]}, {walk[4][1]}, then 1 every {sorted(set(changes(walk[8:])))} DS frames")
	up = counter(nds, ["up"], 5)
	check(up[2][:2] == (0, 4) and up[4][:2] == (0, 8), f"turn right to up: frames {up[2][1]}, {up[4][1]}")
	run = counter(nds, ["down", "b"], 40)
	moving = [r for r in run if r[0] == 5]
	stopped = [r for r in run if r[0] == 1 and r[1] in (16, 17)]
	steps = [t for t in range(1, len(run)) if run[t][2:] != run[t - 1][2:]]
	check(moving and moving[0][1] == 89 and set(changes(moving)) == {2} and steps[1] - steps[0] == 8 and stopped,
	      f"run down: sequence 5 from frame {moving[0][1] if moving else None}, 1 every {sorted(set(changes(moving)))} "
	      f"DS frames, {steps[1] - steps[0]} a step, walk frame 16 after")
	bump = counter(nds, ["up"], 120)
	arrived = next(t for t, r in enumerate(bump) if r[3] == 852)
	still = bump[arrived + 16:]  # after the step onto the last tile
	gaps = changes(still)
	check(len({r[2:] for r in still}) == 1 and gaps.count(4) >= len(gaps) - 4 and len(gaps) >= 12,
	      f"walk into the hedge: still on {still[0][2:]}, the frame up 1 every 4 DS frames in {gaps.count(4)} of {len(gaps)}")
	saved, x, z = feet(nds, sets, None)
	reset, x2, z2 = feet(nds, sets, 0x8000)
	check(saved == 3 and reset == 1 and (x, z) == (x2, z2),
	      f"walk down from {x},{z - 1}: first foot {saved} from the saved frame, {reset} from frame 16")
	return 1 if failed else 0


if __name__ == "__main__":
	code = main()
	sys.stdout.flush()
	os._exit(code)
