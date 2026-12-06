#!/usr/bin/env python3
"""Steps a second with every step drawn (docs/design/pc.md R1), without a window, for each graphics interface.

The stand-in simulation is the test pattern (src/apps/pattern.h) until the game runs. Builds an optimized pt_bench (and pt_view) in
the Flatpak SDK, in build/bench, and runs it there: on the graphics card if one is shared with the sandbox, or on
software drivers with --software.

usage: bench.py [--software] [--seconds S] [--scale N] [--layout one|both] [--frame N] [--require SPEED]
  --frame N      steps drawn for each picture that would be shown (10: 10x on a 60 Hz display)
  --require X    fail unless every interface reaches X times the DS's rate (10: 598 steps a second)
"""
import argparse
import json
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DS_RATE = 33_513_982 / 560_190  # steps a second at 1x (src/platform/pacing.h)


def sdk(software):
	shared = subprocess.run([str(ROOT / "tools" / "build_env.sh")], check=True, capture_output=True, text=True).stdout
	graphics = ["--env=LIBGL_ALWAYS_SOFTWARE=1"] if software else ["--device=dri"]
	return ["flatpak", "run", f"--filesystem={ROOT}", *shared.split(), *graphics,
	        "--command=sh", "org.freedesktop.Sdk//26.08", "-c", 'cd "$0" && exec "$@"', str(ROOT)]


def main():
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("--software", action="store_true")
	parser.add_argument("--seconds", type=float, default=3)
	parser.add_argument("--scale", type=int, default=1)
	parser.add_argument("--layout", choices=["one", "both"], default="one")
	parser.add_argument("--frame", type=int, default=10)
	parser.add_argument("--require", type=float)
	args = parser.parse_args()
	env = sdk(args.software)
	for step in (["cmake", "-S", ".", "-B", "build/bench", "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release"],
	             # pt_view too, so that the optimized one is there to look at (README.md).
	             ["cmake", "--build", "build/bench", "--target", "pt_bench", "pt_view"]):
		if subprocess.run([*env, *step], cwd=ROOT, stdout=subprocess.DEVNULL).returncode:
			return 1
	failed = False
	for api in ("vulkan", "opengl"):
		cmd = [*env, "build/bench/pt_bench", "--api", api, "--seconds", str(args.seconds), "--scale", str(args.scale),
		       "--layout", args.layout, "--frame", str(args.frame)]
		if args.software:
			cmd.append("--software")
		done = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
		if done.returncode:
			print(f"{api}: {done.stderr.strip()}", file=sys.stderr)
			failed = True
			continue
		result = json.loads(done.stdout)
		speed = result["steps_per_second"] / DS_RATE
		print(f"{api:7} {result['device']}: {result['steps_per_second']:.0f} steps/s, {result['ms_per_step']:.3f} ms a "
		      f"step, {speed:.1f}x the DS (scale {result['scale']}, {result['layout']} screen, {result['frame']} a picture)")
		if args.require is not None and speed < args.require:
			print(f"{api}: below {args.require}x", file=sys.stderr)
			failed = True
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
