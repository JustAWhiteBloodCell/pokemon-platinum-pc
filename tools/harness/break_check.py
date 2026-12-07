#!/usr/bin/env python3
"""Checks command 670's break (docs/re/field-moves.md, Break) and the engine's pictures of it
(docs/design/field-moves.md).

From the house state of script_commands.py, as the test-bed script's 73 starts, the test-bed script after 73 is
rewritten to `190 411 0 108 888 1` (Twinleaf, on a path, facing down at tile (108, 889)),
`40 0x8005 0xBEEF`, `670 K 0x8005`, a cry and 2, for K 0 (Cut) and 1 (Rock Smash). The top screen is kept after every
frame from 670's (frame 0) to 100; frame 100 shows the field without the break. Claims checked, for each K, in the
rectangle around the player (REGION):
- from frame 5, the picture changes only on odd frames, to 91: the break shows a new frame of its animation every
  second frame (frames 2 and 3 finish 190's warp);
- from 91 on, the picture is the field's without the break.

With ENGINE_DIR, the pictures eK_N.ppm for N 0 to 100 that `pt_play --zone 411 --at 108,888 --steps 0 --picture
eK.ppm --break K,0,100` writes:
the offset that best lays the engine's field on the game's (frame 0 on frame 100) is found first, from the scenery.
Then at each frame the pixels the break changes, in the game's picture and in the engine's moved by that offset, are
compared: in every frame from 5 to LAST_CHECKED, MIN_NEAR of the pixels of each set must lie within NEAR pixels of a
pixel of the other.

About 1 min. usage: run.sh break_check.py ROM [ENGINE_DIR]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds, SCREEN_W  # noqa: E402
from script_commands import words  # noqa: E402

REGION = (70, 40, 190, 140)  # x0, y0, x1, y1: above the pond, whose water moves
FRAMES = 100
NEAR = 2  # pixels
MIN_NEAR = 0.9  # the share of the pixels one picture's break changes that lie within NEAR of the other's
# Cut's frames from 49 are only printed: the game hides its falling leaves behind the player, the engine not (O92).
LAST_CHECKED = {0: 47, 1: 90}


def pictures(nds: Nds, kind: int) -> dict[int, bytes]:
	"""The top screen after each frame from 670's, by frame."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	patch = words(190, 411, 0, 108, 888, 1) + words(40, 0x8005, 0xBEEF) + words(670, kind, 0x8005) + words(76, 25, 0, 2)
	at, frame = [], [0]
	hooks = {sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, patch),
	         sc.handler(nds, 670): lambda a, n: at.append(frame[0])}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	shots = {}
	for f in range(400):
		frame[0] = f
		if f == 4:
			nds.hold()
		nds.run(1, render=1 if at else 0)
		if at:
			k = f - at[0]
			if k > 0:
				shots[k] = nds.screens()[:SCREEN_W * 192 * 3]
			if k >= FRAMES:
				break
	for a in hooks:
		nds.hook("exec", a, None)
	return shots


def pixel(rgb: bytes, x: int, y: int) -> bytes:
	o = (y * SCREEN_W + x) * 3
	return rgb[o:o + 3]


def changed(rgb: bytes, base: bytes, dx: int = 0, dy: int = 0) -> set[tuple[int, int]]:
	x0, y0, x1, y1 = REGION
	return {(x - dx, y - dy) for y in range(y0 + dy, y1 + dy) for x in range(x0 + dx, x1 + dx)
	        if pixel(rgb, x, y) != pixel(base, x, y)}


def read_ppm(path: Path) -> bytes:
	data = path.read_bytes()
	fields, at = [], 0
	while len(fields) < 4:
		while data[at:at + 1].isspace():
			at += 1
		end = at
		while not data[end:end + 1].isspace():
			end += 1
		fields.append(data[at:end])
		at = end
	return data[at + 1:]


def offset(game: bytes, engine: bytes) -> tuple[int, int]:
	"""The move that lays the engine's field on the game's, by the mean colour difference over the scenery."""
	def score(dx: int, dy: int) -> float:
		total = 0
		for y in range(10, 182, 2):
			for x in range(20, 236, 2):
				total += sum(abs(a - b) for a, b in zip(pixel(game, x, y), pixel(engine, x + dx, y + dy)))
		return total
	return min(((dx, dy) for dx in range(-6, 7) for dy in range(-6, 7)), key=lambda d: score(*d))


def main() -> int:
	if len(sys.argv) not in (2, 3):
		print(__doc__)
		return 2
	engine_dir = Path(sys.argv[2]) if len(sys.argv) == 3 else None
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	ok = True
	for kind in (0, 1):
		shots = pictures(nds, kind)
		base = shots[FRAMES]
		x0, y0, x1, y1 = REGION
		region = lambda rgb: b"".join(rgb[(y * SCREEN_W + x0) * 3:(y * SCREEN_W + x1) * 3] for y in range(y0, y1))  # noqa: E731
		changes = [k for k in range(5, FRAMES + 1) if region(shots[k]) != region(shots[k - 1])]
		want = list(range(5, 92, 2))
		same = [k for k in range(91, FRAMES + 1) if region(shots[k]) != region(base)]
		for name, good, got in ((f"K {kind}: from 5, changes on odd frames 5-91", changes == want, changes),
		                        (f"K {kind}: the field alone from 91", not same, same)):
			print(f"{'ok  ' if good else 'FAIL'} {name}: {got}", flush=True)
			ok &= good
		if engine_dir is None:
			continue
		engine = {k: read_ppm(engine_dir / f"e{kind}_{k}.ppm") for k in range(0, FRAMES + 1)}
		dx, dy = offset(base, engine[0])
		print(f"     K {kind}: the engine's scenery lies ({dx}, {dy}) from the game's", flush=True)
		bad = []
		for k in range(5, 91):
			g, e = changed(shots[k], base), changed(engine[k], engine[0], dx, dy)
			if not g or not e:
				bad += [(k, len(g), len(e))] if g or e else []
				continue
			near = lambda m, other: sum(any((x + i, y + j) in other for i in range(-NEAR, NEAR + 1)  # noqa: E731
			                                for j in range(-NEAR, NEAR + 1)) for x, y in m) / len(m)
			shares = (near(g, e), near(e, g))
			good = min(shares) >= MIN_NEAR
			if k % 2:
				print(f"     K {kind} frame {k}: {len(g)} and {len(e)} pixels, near {shares[0]:.2f} and {shares[1]:.2f}"
				      f"{'' if good else ' (out)'}", flush=True)
			if not good and k <= LAST_CHECKED[kind]:
				bad.append((k, round(shares[0], 2), round(shares[1], 2)))
		print(f"{'ok  ' if not bad else 'FAIL'} K {kind}: frames 5-{LAST_CHECKED[kind]}, {MIN_NEAR:.2f} of each near the "
		      f"other: {bad}", flush=True)
		ok &= not bad
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
