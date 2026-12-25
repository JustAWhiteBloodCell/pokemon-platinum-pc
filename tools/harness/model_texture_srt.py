#!/usr/bin/env python3
"""Which way a texture SRT animation's S and T tracks move the drawn picture (docs/re/animations-3d.md, Texture SRT
animation; O298): s' = (s - S) x scale S, t' = (t + T) x scale T, so where S falls the picture goes left on a
texture whose s runs right, and where T falls, down.

Model 242, the Pastoria Gym's water (zone 122), moves in both: S and T fall from 0 to -1 over 121 frames, scales 1.
From the ROM: its BTA0's one material, the shapes the model draws with that material, and on them which way s and t
run along the model's x and z (the signs of ds/dx and dt/dz over the shapes' edges, the same on every edge). Its
nodes have no rotation (models.md, a node's bit 1) and buildings are placed unturned (maps.md). The field camera has no turn but its tilt (overworld-view.md, The field camera: only the first angle is not 0, the eye
south of the target), so +x is right on the screen and +z down. The formula then gives the picture's direction on
each axis from the tracks' change over the frames looked at; the old sign of S (s + S, before c68bfcc9) gives the
other way across.

In the harness, from the house state of script_commands.py: as the test-bed script's 73 starts, the script after it is
rewritten to a warp (190) into zone 122 at TILE, and 2 (as field_water.py). After LOAD frames, the top screen's REGION
is read at frames 0, STEP, 2 STEP ...; between each two the picture's shift is the (dx, dy) that maps most of the
pixels that changed onto the later picture (character_looks.py's shift(), on both axes). Checked for each: its signs
on x and y are the formula's, and it matches more of those pixels than the best shift with the old sign's signs.

What this shows is for model 242 (scales 1, no turn); a scale other than 1, a turn, and drawings outside the field are
not run. About 5 s. usage: run.sh tools/harness/model_texture_srt.py ROM [--shots]
"""
import collections
import os
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import check_models as cm  # noqa: E402
import script_commands as sc  # noqa: E402
from check_textures import Claims, dictionary, header  # noqa: E402
from ndsfs import Narc, Rom, lz10_member, span, u16, u32  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MODEL, ZONE, TILE = 242, 122, (13, 30)
WARP, END = 190, 2
BUILD_MODELS = "fielddata/build_model/build_model.narc"
LOAD = 200
STEP, STEPS = 16, 4  # frames between pictures; the water's pose changes every 2 frames (moving-models.md)
REGION = (140, 56, 212, 110)  # x0, y0, x1, y1 of the top screen: water east of the player, nothing else moving
REACH = 8  # the largest shift looked for, pixels each way
W = 256
SELECT_MATERIAL, DRAW_SHAPE = (0x04, 0x24, 0x44), 0x05  # render commands (models.md)
NO_ROTATION = 2  # a node's flag (models.md)
# Vertices a polygon of each primitive (BEGIN's low bits): triangles, quads, then strips (0: any 3 in a row).
POLYGON = (3, 4, 0, 0)


def sign(v):
	return (v > 0) - (v < 0)


def bta0(rom, model):
	"""The model's one BTA0 (moving-models.md, The list): its material name, frame count and S and T tracks, a value a
	frame (a constant track as one value repeated)."""
	ids = {path: i for i, path in rom.names.items()}
	entries, files = Narc(rom.file(ids[cm.MODEL_ANIMATION_LIST])), Narc(rom.file(ids[cm.MODEL_ANIMATIONS]))
	e = entries.member(model)
	found = []
	for k in range(cm.LIST_SLOTS):
		m = struct.unpack("<i", span(e, cm.LIST_MEMBERS + 4 * k, 4))[0]
		if m >= 0:
			d = files.member(m)
			d = bytes(lz10_member(d) or d)
			if d[:4] == b"BTA0":
				found.append(d)
	if len(found) != 1:
		raise SystemExit(f"model {model}: {len(found)} BTA0, not 1")
	d = found[0]
	a, _ = cm.one_animation(d, Claims(), "BTA0", b"SRT0", b"M\0AT")
	names, _ = dictionary(d, a + 8, Claims(), 40)
	frames, materials = cm.srt_tracks(d)
	if len(materials) != 1:
		raise SystemExit(f"model {model}: {len(materials)} materials move, not 1")
	tracks = materials[0]
	whole = lambda v: v if isinstance(v, list) else [v] * frames  # noqa: E731
	return (names[0][0].rstrip(b"\0"), frames, whole(tracks[cm.SRT_SHIFT_S]), whole(tracks[cm.SRT_SHIFT_T]),
	        tracks[cm.SRT_SCALE_S], tracks[cm.SRT_SCALE_T])


def texture_axes(rom, model, material_name):
	"""The signs of ds/dx and dt/dz on the shapes the model draws with the material: from each edge of its polygons
	along x alone (z and y the same) and along z alone. Fails unless every such edge gives one sign."""
	ids = {path: i for i, path in rom.names.items()}
	d = Narc(rom.file(ids[BUILD_MODELS])).member(model)
	d = bytes(lz10_member(d) or d)
	claim = Claims()
	blocks = header(d, claim, 2, exact=False)
	entries, _ = dictionary(d, blocks[b"MDL0"] + 8, claim, 4)
	m = blocks[b"MDL0"] + u32(entries[0][1], 0)
	sbc, mat, shp = u32(d, m + 4), u32(d, m + 8), u32(d, m + 12)
	nodes, _ = dictionary(d, m + 0x40, claim, 4)
	if any(not u16(d, m + 0x40 + u32(e, 0)) & NO_ROTATION for _, e in nodes):
		raise SystemExit(f"model {model}: a node is turned; its axes are not the model's")
	materials, _ = dictionary(d, m + mat + 4, claim, 4)
	index = [n.rstrip(b"\0") for n, _ in materials].index(material_name)
	ops, _ = cm.render_commands(d, m + sbc, m + mat, claim, collections.Counter())
	shapes, current = set(), None
	for op, a in ops:
		if op in SELECT_MATERIAL:
			current = a[0]
		elif op == DRAW_SHAPE and current == index:
			shapes.add(a[0])
	entries, _ = dictionary(d, m + shp, claim, 4)
	along_x, along_z = set(), set()
	for k in sorted(shapes):
		o = m + shp + u32(entries[k][1], 0)
		start, length = u32(d, o + 8), u32(d, o + 12)
		x = y = z = s = t = 0
		size, recent = 3, []
		for op, a in cm.display_list(d, o + start, o + start + length, claim):
			if op == cm.TEXCOORD:
				s, t = cm.s16(a[0] & 0xFFFF), cm.s16(a[0] >> 16)
				continue
			if op == cm.BEGIN:
				size, recent = POLYGON[a[0] & 3], []
				continue
			if op not in cm.VERTEX:
				continue
			if op == 0x23:
				x, y, z = cm.s16(a[0] & 0xFFFF), cm.s16(a[0] >> 16), cm.s16(a[1] & 0xFFFF)
			elif op == 0x24:
				x, y, z = (cm.sx(a[0] >> b & 0x3FF, 10) << 6 for b in (0, 10, 20))
			elif op == 0x25:
				x, y = cm.s16(a[0] & 0xFFFF), cm.s16(a[0] >> 16)
			elif op == 0x26:
				x, z = cm.s16(a[0] & 0xFFFF), cm.s16(a[0] >> 16)
			elif op == 0x27:
				y, z = cm.s16(a[0] & 0xFFFF), cm.s16(a[0] >> 16)
			elif op == 0x28:
				x, y, z = x + cm.sx(a[0] & 0x3FF, 10), y + cm.sx(a[0] >> 10 & 0x3FF, 10), z + cm.sx(a[0] >> 20 & 0x3FF, 10)
			if size and len(recent) == size:
				recent = []  # separate triangles and quads: a new polygon
			for lx, ly, lz, ls, lt in recent:
				if y == ly and z == lz and x != lx and s != ls:
					along_x.add(sign(s - ls) * sign(x - lx))
				if y == ly and x == lx and z != lz and t != lt:
					along_z.add(sign(t - lt) * sign(z - lz))
			recent = recent[-2:] + [(x, y, z, s, t)] if not size else recent + [(x, y, z, s, t)]
	if claim.bad or len(along_x) != 1 or len(along_z) != 1:
		raise SystemExit(f"model {model}, material {material_name!r}: ds/dx signs {along_x}, dt/dz signs {along_z}")
	return along_x.pop(), along_z.pop(), sorted(shapes)


def picture(nds):
	rgb = nds.screens()
	x0, y0, x1, y1 = REGION
	return b"".join(rgb[(y * W + x0) * 3:(y * W + x1) * 3] for y in range(y0, y1))


def misses(a, b):
	"""For each (dx, dy), how many of the pixels that changed from a to b it does not map onto b; and how many changed."""
	x0, y0, x1, y1 = REGION
	width, height = x1 - x0, y1 - y0
	px = lambda p, x, y: p[(y * width + x) * 3:(y * width + x) * 3 + 3]  # noqa: E731
	changed = [(x, y) for y in range(REACH, height - REACH) for x in range(REACH, width - REACH)
	           if px(a, x, y) != px(b, x, y)]
	return {(dx, dy): sum(1 for x, y in changed if px(a, x, y) != px(b, x + dx, y + dy))
	        for dy in range(-REACH, REACH + 1) for dx in range(-REACH, REACH + 1)}, len(changed)


def best(missed, way):
	"""The shift with the fewest misses among those whose signs on x and y are `way` (a 0 sign: that axis 0)."""
	return min((n, d) for d, n in missed.items() if (sign(d[0]), sign(d[1])) == way)


def warped(nds):
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	done = []

	def on73(addr, n):
		if not done:
			done.append(1)
			nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, ZONE, 0, *TILE, 0) + words(END))

	hook = sc.handler(nds, 73)
	nds.hook("exec", hook, on73)
	nds.hold("a")
	nds.run(4)
	nds.hold()
	nds.run(LOAD)
	nds.hook("exec", hook, None)


def main():
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	shots = "--shots" in sys.argv
	rom = Rom(Path(sys.argv[1]).read_bytes())
	name, frames, track_s, track_t, scale_s, scale_t = bta0(rom, MODEL)
	s_along_x, t_along_z, shapes = texture_axes(rom, MODEL, name)
	print(f"model {MODEL}: {frames} frames, S {track_s[0]} to {track_s[-1]}, "
	      f"T {track_t[0]} to {track_t[-1]}, scales {scale_s}, {scale_t} (of {cm.ONE}); shapes {shapes}: "
	      f"ds/dx {s_along_x:+d}, dt/dz {t_along_z:+d}", flush=True)
	# Content at s0 shows where s - S = s0, so it goes the way S goes in s; at t0 where t + T = t0, against T.
	falling_s, falling_t = sign(track_s[-1] - track_s[0]), sign(track_t[-1] - track_t[0])
	if any(sign(b - a) not in (0, falling_s) for a, b in zip(track_s, track_s[1:])) or \
	   any(sign(b - a) not in (0, falling_t) for a, b in zip(track_t, track_t[1:])):
		raise SystemExit("a track turns back within its round; the direction over a step is not its ends'")
	want = (falling_s * s_along_x, -falling_t * t_along_z)
	old = (-falling_s * s_along_x, want[1])
	print(f"the page's formula: the picture moves ({want[0]:+d}, {want[1]:+d}) on x, y; with the old sign of S "
	      f"({old[0]:+d}, {old[1]:+d})", flush=True)

	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	warped(nds)
	nds.run(2, render=2)
	pictures = [picture(nds)]
	if shots:
		nds.screenshot(ROOT / ".harness/shots/texture-srt-0.png")
	for k in range(STEPS):
		nds.run(STEP - 2)
		nds.run(2, render=2)
		pictures.append(picture(nds))
		if shots:
			nds.screenshot(ROOT / f".harness/shots/texture-srt-{k + 1}.png")
	failed = False
	for k, (a, b) in enumerate(zip(pictures, pictures[1:])):
		missed, changed = misses(a, b)
		bad, (dx, dy) = min((n, d) for d, n in missed.items())
		old_bad, (ox, oy) = best(missed, old)
		ok = (sign(dx), sign(dy)) == want and bad < old_bad
		failed |= not ok
		print(f"frames {k * STEP} to {(k + 1) * STEP}: the picture moved ({dx:+d}, {dy:+d}), {changed - bad} of "
		      f"{changed} changed pixels matched; the old sign's best ({ox:+d}, {oy:+d}) {changed - old_bad}; "
		      f"as the formula: {'ok' if ok else 'differs'}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	code = main()
	sys.stdout.flush()
	os._exit(code)  # the emulator's teardown may crash after pictures
