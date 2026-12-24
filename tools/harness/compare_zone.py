#!/usr/bin/env python3
"""Compares a zone drawn by the engine with the game's own picture in the harness (docs/design/overworld-view.md).

Reads the game's camera from a save state (tools/harness/zone_camera.py, in the harness), draws the zone with pt_zone
from the same camera block at the DS's 256x192, and compares the two top screens:

- pixels: the share whose colors are within a tolerance, at the best shift of up to 4 pixels and at none;
- edges: the share of the game's edge pixels with an edge of ours within a pixel, the same for ours against the game's.
  Edges follow geometry and texture choice, and not shading, which the engine does not do yet (O21).

A shift other than (0, 0) or low edge agreement means the camera, the placement or the textures differ. Pictures of the
game are written to .harness/work only, never to the repository.

usage: compare_zone.py ROM [--state STATE] [--zone N] [--wide] [--build DIR]
  --state  a save state in the overworld; .harness/states/grass-jit.dst by default (Route 201, zone 342)
  --zone   the zone the state stands in; 342 by default
  --wide   first change the camera block in the game's RAM (zone_camera.py --wide) and draw both from the changed block
  --build  where pt_zone is built; build/check-sdk by default
"""
import argparse
import json
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
WORK = ROOT / ".harness" / "work"
W, H = 256, 192
TOLERANCE = 24  # per channel, of 255: the DS has 5 bits a channel, and DeSmuME's and the engine's rounding differ
SHIFT = 4


def sdk(rom):
	shared = subprocess.run([str(ROOT / "tools" / "build_env.sh")], check=True, capture_output=True, text=True).stdout
	return ["flatpak", "run", f"--filesystem={ROOT}", f"--filesystem={WORK}", *shared.split(), f"--filesystem={rom}:ro",
	        "--env=LIBGL_ALWAYS_SOFTWARE=1", "--env=ASAN_OPTIONS=detect_leaks=0", "--command=sh", "org.freedesktop.Sdk//26.08",
	        "-c", 'cd "$0" && exec "$@"', str(ROOT)]


def read_ppm(path):
	data = path.read_bytes()
	magic, size, depth, pixels = data.split(b"\n", 3)
	w, h = map(int, size.split())
	if magic != b"P6" or (w, h) != (W, H) or depth != b"255":
		raise ValueError(f"{path}: not a {W}x{H} picture")
	return pixels[:W * H * 3]


def pixel(rgb, x, y):
	at = (y * W + x) * 3
	return rgb[at:at + 3]


def close(a, b):
	return max(abs(p - q) for p, q in zip(a, b)) <= TOLERANCE


def pixels(game, ours, dx, dy):
	"""Share of pixels within the tolerance when ours is moved by (dx, dy), over the overlap."""
	same = total = 0
	for y in range(max(0, dy), min(H, H + dy)):
		for x in range(max(0, dx), min(W, W + dx)):
			total += 1
			same += close(pixel(game, x, y), pixel(ours, x - dx, y - dy))
	return same / total


def edges(rgb):
	"""Pixels whose color differs from the one right or below by more than the tolerance."""
	out = set()
	for y in range(H - 1):
		for x in range(W - 1):
			p = pixel(rgb, x, y)
			if not close(p, pixel(rgb, x + 1, y)) or not close(p, pixel(rgb, x, y + 1)):
				out.add((x, y))
	return out


def covered(a, b):
	"""Share of the edges in a with an edge of b within a pixel."""
	if not a:
		return 1.0
	near = sum(any((x + i, y + j) in b for i in (-1, 0, 1) for j in (-1, 0, 1)) for x, y in a)
	return near / len(a)


def main():
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("rom")
	parser.add_argument("--state", default=str(ROOT / ".harness" / "states" / "grass-jit.dst"))
	parser.add_argument("--zone", type=int, default=342)
	parser.add_argument("--wide", action="store_true")
	parser.add_argument("--build", default="build/check-sdk")
	args = parser.parse_args()
	rom = pathlib.Path(args.rom).resolve()
	WORK.mkdir(parents=True, exist_ok=True)
	name = "zone-" + str(args.zone) + ("-wide" if args.wide else "")
	game_rgb, ours_ppm = WORK / (name + "-game.rgb"), WORK / (name + "-ours.ppm")

	harness = [str(ROOT / "tools" / "harness" / "run.sh"), str(ROOT / "tools" / "harness" / "zone_camera.py"), str(rom),
	           args.state, str(game_rgb)] + (["--wide"] if args.wide else [])
	# The harness's own log goes to stderr and is dropped; the result is the one JSON line on stdout.
	done = subprocess.run(harness, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
	lines = [l for l in done.stdout.splitlines() if l.startswith("{")]
	if not lines:
		print("the harness gave no result", file=sys.stderr)
		return 1
	result = json.loads(lines[-1])
	if "error" in result:
		print(result["error"], file=sys.stderr)
		return 1
	c = result["camera"]
	block = [c["sin"], c["cos"], c["aspect"], c["near"], c["far"], *c["eye"], *c["target"]]
	target = [v / 4096 for v in c["target"]]
	# A flat camera, without perspective, is the zone's own, which pt_zone reads from the ROM.
	view = [] if c["flat"] else ["--game-camera", ",".join(str(v) for v in block)]
	drawn = subprocess.run([*sdk(rom), f"{args.build}/pt_zone", "--software", "--rom", str(rom), "--zone", str(args.zone),
	                        "--at", ",".join(f"{v:.4f}" for v in target), "--around", str(c["far"] / 4096 + 256),
	                        *view, "--picture", str(ours_ppm)],
	                       cwd=ROOT, capture_output=True, text=True)
	if drawn.returncode:
		print(drawn.stdout, drawn.stderr, file=sys.stderr)
		return 1
	game, ours = game_rgb.read_bytes()[:W * H * 3], read_ppm(ours_ppm)
	at_zero = pixels(game, ours, 0, 0)
	best = max(((pixels(game, ours, dx, dy), dx, dy) for dx in range(-SHIFT, SHIFT + 1) for dy in range(-SHIFT, SHIFT + 1)))
	game_edges, our_edges = edges(game), edges(ours)
	report = {
		"zone": args.zone, "wide": args.wide, "camera": {k: c[k] for k in ("sin", "cos", "aspect", "near", "far", "eye", "target")},
		"block_kept": result.get("wide_kept"), "disp3dcnt": result["disp3dcnt"],
		"eye_from_distance_and_angles": result["eye_from_angles"],
		"pixels_alike": round(at_zero, 4), "best_shift": [best[1], best[2]], "pixels_alike_at_best": round(best[0], 4),
		"game_edges_matched": round(covered(game_edges, our_edges), 4),
		"our_edges_matched": round(covered(our_edges, game_edges), 4),
		"pictures": [str(game_rgb), str(ours_ppm)],
	}
	print(json.dumps(report, indent=1))
	return 0


if __name__ == "__main__":
	sys.exit(main())
