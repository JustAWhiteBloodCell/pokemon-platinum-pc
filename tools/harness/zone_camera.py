#!/usr/bin/env python3
"""Reads the game's field camera from a save state, checks what its values mean by changing them, and writes the top
screen, for tools/harness/compare_zone.py (docs/design/overworld-view.md).

Runs inside the harness (tools/harness/run.sh). Prints one line of JSON: the camera, how each change came out, and the
3D engine's display control register. Writes the top screen as raw RGB (256x192x3) to OUT.

usage: run.sh tools/harness/zone_camera.py ROM STATE OUT.rgb [--wide]
  --wide  before drawing, double the field of view and raise the eye by 64 units in the camera block, to see whether
          the game draws from the block (it does if the picture follows; compare_zone.py checks that it does)
"""
import json
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402

FRAMES = 4  # two to settle after the load, two drawn (a picture needs two, docs/harness.md)
WALK = 16  # frames: a step is 16 frames at walking pace
ONE = 4096


def s32(data, at):
	return struct.unpack_from("<i", data, at)[0]


def find_camera(ram):
	"""Offsets in main RAM of camera blocks: sin and cos of half the field of view, the aspect, near, far, the eye,
	the point looked at, and the up vector (0, 1, 0), 4.12 fixed point, then the distance and the angles."""
	found = []
	up = struct.pack("<3i", 0, ONE, 0)
	at = ram.find(up)
	while at != -1:
		start = at - 11 * 4
		if start >= 0 and at % 4 == 0:
			sin, cos, aspect, near, far = struct.unpack_from("<5i", ram, start)
			if 0 < sin < ONE and 0 < cos <= ONE and abs(sin * sin + cos * cos - ONE * ONE) < ONE * 16 and 0 < near < far:
				found.append(start)
		at = ram.find(up, at + 4)
	return found


def read_camera(nds, start):
	base = 0x02000000 + start
	data = nds.read(base, 0x4C)
	sin, cos, aspect, near, far = struct.unpack_from("<5i", data, 0)
	eye = struct.unpack_from("<3i", data, 20)
	target = struct.unpack_from("<3i", data, 32)
	distance = s32(data, 56)
	angles = struct.unpack_from("<3H", data, 60)
	flat, persp = struct.unpack_from("<BxH", data, 68)
	return {"address": base, "sin": sin, "cos": cos, "aspect": aspect, "near": near, "far": far, "eye": eye,
	        "target": target, "distance": distance, "angles": angles, "perspective": persp, "flat": flat}


def table(function, angle):
	"""The game's sine table: 4096 entries to a turn of 65536, each in 4096ths."""
	return round(ONE * function((angle % 0x10000 >> 4) * 2 * math.pi / 4096)) / ONE


def predicted_eye(camera):
	"""The eye if it is the point looked at plus the distance along the angle: x angle as a rotation below the
	horizon, y angle as a turn about the vertical (both in 65536ths of a turn)."""
	pitch, yaw = camera["angles"][:2]
	d = camera["distance"]
	t = camera["target"]
	across = d * table(math.cos, pitch)
	return (t[0] + across * table(math.sin, yaw), t[1] + d * table(math.sin, -pitch), t[2] + across * table(math.cos, yaw))


def close(a, b, tolerance):
	return all(abs(x - y) <= tolerance for x, y in zip(a, b))


def main():
	if len(sys.argv) not in (4, 5) or (len(sys.argv) == 5 and sys.argv[4] != "--wide"):
		print(__doc__)
		return 2
	rom, state, out = sys.argv[1:4]
	wide = len(sys.argv) == 5
	written = None
	nds = Nds(rom)
	nds.load(state)
	nds.run(FRAMES - 2)
	if wide:
		at = find_camera(bytes(nds.region("main")))
		if at:
			base = 0x02000000 + at[0]
			half = 0x05C1 * 2 * math.pi / 0x10000 * 2
			written = round(ONE * math.sin(half))
			nds.w32(base, written)
			nds.w32(base + 4, round(ONE * math.cos(half)))
			nds.w32(base + 24, s32(nds.read(base + 24, 4), 0) + 64 * ONE)
	nds.run(2, render=2)
	ram = bytes(nds.region("main"))
	blocks = find_camera(ram)
	if not blocks:
		print(json.dumps({"error": "no camera block found"}), flush=True)
		return 1
	cameras = [read_camera(nds, b) for b in blocks]
	camera = cameras[0]
	with open(out, "wb") as f:
		f.write(nds.screens()[:256 * 192 * 3])
	result = {"camera": camera, "others": len(cameras) - 1, "disp3dcnt": nds.u16(0x04000060),
	          "eye_from_angles": close(predicted_eye(camera), camera["eye"], ONE)}

	# Changes, each from the same state: does the game rebuild the eye and the projection from these values? It does so
	# when the camera moves, so the player walks a tile to the left after each change.
	checks = {}
	base = camera["address"]
	for name, offset, value, size in (("distance", 56, camera["distance"] * 3 // 2, 4),
	                                  ("pitch", 60, (camera["angles"][0] - 0x0800) % 0x10000, 2),
	                                  ("yaw", 62, 0x2000, 2),
	                                  ("perspective", 70, camera["perspective"] * 2, 2)):
		nds.load(state)
		nds.run(FRAMES - 2)
		(nds.w32 if size == 4 else nds.w16)(base + offset, value)
		nds.hold("left")
		nds.run(WALK)
		nds.hold()
		nds.run(WALK)
		after = read_camera(nds, base - 0x02000000)
		half = after["perspective"] * 2 * math.pi / 0x10000
		checks[name] = {
			"written": value,
			"kept": (after["distance"] if size == 4 else struct.unpack_from("<H", nds.read(base + offset, 2))[0]) == value,
			"eye_from_angles": close(predicted_eye(after), after["eye"], ONE),
			"target_moved": after["target"] != camera["target"],
			"offset": [e - t for e, t in zip(after["eye"], after["target"])],
			"sin_cos": [after["sin"], after["cos"]],
			"eye_moved": not close(after["eye"], camera["eye"], 0),
			"projection_from_perspective": abs(after["sin"] - ONE * math.sin(half)) < 16 and abs(after["cos"] - ONE * math.cos(half)) < 16,
		}
	result["checks"] = checks
	result["wide"] = wide
	result["wide_kept"] = written is not None and camera["sin"] == written if wide else None
	print(json.dumps(result), flush=True)
	return 0


if __name__ == "__main__":
	sys.exit(main())
