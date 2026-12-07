#!/usr/bin/env python3
"""Checks which frame of the player's character the game shows during a walk, and where (docs/design/play.md, "The
player's character").

From grass-jit.dst (Route 201, facing right, open ground down and left), the player walks three tiles down, then
from the same state three tiles left. Every frame is drawn and the player's texture set (mmodel.narc member 90) is
decoded here and matched pixel by pixel near the middle of the top screen: the frame whose opaque texels best match
the picture, and its top-left corner. The picture trails the game's state by PICTURE_LAG frames (the facing word and
the first movement of the position show that many frames later on the screen); frames are counted from the first
frame of each step, the one before the position first moves.

Claims checked: standing facing right shows frame 13 or 15 (the two standing frames are the same picture) at (113,
69); a step of 16 frames stands for its frames 0-6 and puts a foot forward for 7-14, the group's fourth frame leaving
a tile whose x + z is odd and its second leaving an even one. A frame is classed (standing, a foot forward, which
foot) only when that class's match leads the other's by MARGIN: on the path the feet blend with the ground and many
frames are not. No classed frame may disagree, and each of the three steps must show both halves among those classed, in one walk or
the other. Prints one line a walk and exits 1 if any differs. About
30 s. usage: run.sh tools/harness/character_frames.py ROM
"""
import os
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from check_textures import dictionary  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

STATE = ROOT / ".harness/states/grass-jit.dst"
PLAYER = 0x022A1A40  # the player's facing word in this state (field-movement.md)
POS_X, POS_Z = PLAYER - 0x28 + 0x70, PLAYER - 0x28 + 0x78  # 16.16 tiles
PICTURE_LAG = 4
STAND_AT = (113, 69)
GROUPS = {"down": 4, "left": 8, "right": 12}  # first frame of the facing's group, from 0


def frames(rom):
	"""Frame number (1-32) to (width, height, texels as 15-bit colours or None for transparent)."""
	ids = {p: i for i, p in rom.names.items()}
	m = Narc(rom.file(ids["data/mmodel/mmodel.narc"])).member(90)
	b = m.find(b"TEX0")
	texels, pal_dict, pal = (struct.unpack_from("<I", m, b + o)[0] for o in (20, 52, 56))
	names, _ = dictionary(m, b + struct.unpack_from("<H", m, b + 14)[0], lambda ok, what: None, 8)
	palettes, _ = dictionary(m, b + pal_dict, lambda ok, what: None, 4)
	at = b + pal + struct.unpack_from("<H", palettes[0][1], 0)[0] * 8
	colors = [struct.unpack_from("<H", m, at + 2 * i)[0] & 0x7FFF for i in range(16)]
	out = {}
	for name, entry in names:
		p = struct.unpack_from("<I", entry, 0)[0]
		w, h, start = 8 << (p >> 20 & 7), 8 << (p >> 23 & 7), b + texels + (p & 0xFFFF) * 8
		index = [m[start + i // 2] >> (4 * (i & 1)) & 15 for i in range(w * h)]
		out[int(name.rsplit(b".", 1)[1])] = (w, h, [colors[i] if i else None for i in index])
	return out


def near(rgb, c):
	return all(abs(rgb[j] - (c >> 5 * j & 31) * 255 // 31) <= 12 for j in range(3))


def match(screen, sets):
	"""(score, frame, x, y) of the best frame and place: the share of its opaque texels the picture shows."""
	best = None
	for k, (w, h, texels) in sets.items():
		for oy in range(64, 76):
			for ox in range(110, 117):
				hit = tot = 0
				for i, c in enumerate(texels):
					if c is None:
						continue
					tot += 1
					o = ((oy + i // w) * 256 + ox + i % w) * 3
					hit += near(screen[o:o + 3], c)
				if best is None or hit / tot > best[0]:
					best = (hit / tot, k, ox, oy)
	return best


MARGIN = 0.01  # a frame is classed only when one class's best score leads the other's by this much


def walk(nds, sets, key):
	"""The standing picture before the walk, then per frame the shown frame's place in its group of four (0
	standing, 1 or 3 a foot forward, "step" when neither foot leads; None when no class leads by MARGIN), and the
	position."""
	nds.load(STATE)
	nds.hold(key)
	start, seen, positions = None, [], []
	group = GROUPS[key]
	for t in range(60):
		nds.run(1, render=1)
		screen = nds.screens()
		if t == PICTURE_LAG:  # still the picture of the state before the key
			start = match(screen, {k: sets[k] for k in (13, 15)})
		scores = {i: match(screen, {group + i + 1: sets[group + i + 1]})[0] for i in range(4)}
		stand, step = max(scores[0], scores[2]), max(scores[1], scores[3])
		if stand > step + MARGIN:
			seen.append(0)
		elif step > stand + MARGIN:
			# Which foot, when one leads; else only that a foot is forward.
			seen.append(1 if scores[1] > scores[3] + MARGIN else 3 if scores[3] > scores[1] + MARGIN else "step")
		else:
			seen.append(None)
		positions.append((nds.u32(POS_X), nds.u32(POS_Z)))
	nds.hold()
	return start, seen, positions


def expected(positions, at):
	"""The frame the claims give for the game's state at index `at`, or None outside a step."""
	moving = [i for i in range(1, len(positions)) if positions[i] != positions[i - 1]]
	first = moving[0] - 1
	if at < first:
		return None
	step, f = divmod(at - first, 16)
	x, z = (v >> 16 for v in positions[first + 16 * step])
	return 3 if f in range(7, 15) and (x + z) % 2 else 1 if f in range(7, 15) else 0


def step_of(positions, at):
	moving = [i for i in range(1, len(positions)) if positions[i] != positions[i - 1]]
	return (at - (moving[0] - 1)) // 16


def main():
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	rom = Rom(Path(sys.argv[1]).read_bytes())
	sets = frames(rom)
	nds = Nds(sys.argv[1])
	failed, phases = False, set()
	for key in ("down", "left"):
		start, seen, positions = walk(nds, sets, key)
		bad, classed, total = [], 0, 0
		for t in range(PICTURE_LAG, 60):
			want = expected(positions, t - PICTURE_LAG)
			if want is None:
				continue
			total += 1
			if seen[t] is not None:
				classed += 1
				phases.add((step_of(positions, t - PICTURE_LAG), want != 0))
				if seen[t] != want and not (seen[t] == "step" and want in (1, 3)):
					bad.append((t, seen[t], want))
		ok = start[1] in (13, 15) and start[2:] == STAND_AT and not bad
		failed |= not ok
		print(f"walk {key}: standing frame {start[1]} at {start[2:]}; {classed} of {total} frames classed, "
		      f"{len(bad)} against the claims {bad[:4]}: "
		      f"{'ok' if ok else 'DIFFERS'}", flush=True)
	# Each of the three steps shows both a standing and a foot-forward frame among those classed, in one walk or the
	# other: going down the feet stand out from the path, going left the standing frames do.
	covered = all((n, forward) in phases for n in range(3) for forward in (False, True))
	print(f"every step's halves seen in one walk or the other: {'ok' if covered else sorted(phases)}", flush=True)
	return 1 if failed or not covered else 0


if __name__ == "__main__":
	sys.stdout.flush()
	os._exit(main())  # the library can crash on teardown after drawing; the result is printed by then
