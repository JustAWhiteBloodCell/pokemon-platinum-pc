#!/usr/bin/env python3
"""Steps a second with every step drawn (docs/design/pc.md R1), without a window, for each graphics interface.

With --play, what is measured is pt_play: the field's step in Lua and the zone around the player drawn, the player
walking a fixed tour (docs/design/play.md). Without it, the test pattern (src/apps/pattern.h). Builds an optimized pt_bench (and pt_view) in
the Flatpak SDK, in build/bench, and runs it there: on the graphics card if one is shared with the sandbox, or on
software drivers with --software.

usage: bench.py [--software] [--seconds S] [--scale N] [--layout one|both] [--frame N] [--require SPEED]
                [--rules FOLDER] [--engine lua54|luajit] [--no-draw] [--zone N [--rom ROM]] [--play N [--rom ROM]]
                [--no-moments] [--build-only]
  --rules FOLDER the step by the Lua rules there (docs/design/scripting.md), not the C++ one; also times reloads
  --frame N      steps drawn for each picture that would be shown (10: 10x on a 60 Hz display)
  --require X    fail unless every interface reaches X times the DS's rate (10: 598 steps a second)
  --zone N       draw zone N of the player's ROM (--rom, or PT_ROM) each step, through the field camera walking across
                 it, instead of the test pattern
  --play N       pt_play from zone N of the player's ROM: R1's benchmark (docs/design/pc.md)
  --no-moments   with --play, the time machine takes no moments: run with and without it to see what they cost
  --build-only   build what a run needs and stop, so that a run after it only measures
"""
import argparse
import json
import os
import pathlib
import signal
import subprocess
import sys

import fetch

ROOT = pathlib.Path(__file__).resolve().parent.parent
DS_RATE = 33_513_982 / 560_190  # steps a second at 1x (src/platform/pacing.h)
# The most one interface's run may take: a 3 s bench takes under 30 s, even on a busy machine. A run past it (pt_play
# once hung in a deadlock and ignored SIGTERM) is killed with its process group.
RUN_TIMEOUT = 300
LAST_LINES = 3


def run_bounded(cmd, timeout, **kwargs):
	"""The command's (exit code, stdout, stderr); the exit code is None when it ran past `timeout` seconds and was
	killed, with every process in its group."""
	with subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, start_new_session=True,
	                      **kwargs) as run:
		try:
			out, err = run.communicate(timeout=timeout)
			return run.returncode, out, err
		except subprocess.TimeoutExpired:
			os.killpg(run.pid, signal.SIGKILL)
			out, err = run.communicate()
			return None, out, err


def timed_out(api, timeout, err):
	"""The failure line of a run killed at its timeout, with its last lines of stderr."""
	last = [line.strip() for line in err.splitlines() if line.strip()][-LAST_LINES:]
	return f"{api}: timed out after {timeout} s; its last lines: {' | '.join(last) if last else 'no output'}"


def sdk(software, rom=None):
	shared = subprocess.run([str(ROOT / "tools" / "build_env.sh")], check=True, capture_output=True, text=True).stdout
	graphics = ["--env=LIBGL_ALWAYS_SOFTWARE=1"] if software else ["--device=dri"]
	readable = [f"--filesystem={rom}:ro"] if rom else []
	return ["flatpak", "run", f"--filesystem={ROOT}", *shared.split(), *graphics, *readable,
	        "--command=sh", "org.freedesktop.Sdk//26.08", "-c", 'cd "$0" && exec "$@"', str(ROOT)]


def main():
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("--software", action="store_true")
	parser.add_argument("--seconds", type=float, default=3)
	parser.add_argument("--scale", type=int, default=1)
	parser.add_argument("--layout", choices=["one", "both"], default="one")
	parser.add_argument("--frame", type=int, default=10)
	parser.add_argument("--require", type=float)
	parser.add_argument("--rules")
	parser.add_argument("--engine", choices=["lua54", "luajit"], default="lua54")
	parser.add_argument("--no-draw", action="store_true")
	parser.add_argument("--zone", type=int)
	parser.add_argument("--play", type=int)
	parser.add_argument("--no-moments", action="store_true")
	parser.add_argument("--build-only", action="store_true")
	parser.add_argument("--rom", default=os.environ.get("PT_ROM"))
	args = parser.parse_args()
	rom = None
	if args.zone is not None or args.play is not None:
		if not args.rom:
			print("--zone and --play need the ROM: --rom or PT_ROM", file=sys.stderr)
			return 1
		rom = pathlib.Path(args.rom).resolve()
	fetch.fetch()
	env = sdk(args.software, rom)
	for step in (["cmake", "-S", ".", "-B", "build/bench", "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release"],
	             # pt_view and pt_zone too, so that the optimized ones are there to look at (README.md).
	             ["cmake", "--build", "build/bench", "--target", "pt_bench_lua54", "pt_bench_luajit",
	              "pt_view_lua54", "pt_zone", "pt_play"]):
		built = subprocess.run([*env, *step], cwd=ROOT, capture_output=True, text=True)
		if built.returncode:
			print(built.stdout[-4000:], built.stderr[-4000:], sep="\n", file=sys.stderr)
			return 1
	if args.build_only:
		return 0
	failed = False
	for api in ("vulkan", "opengl"):
		cmd = [*env, f"build/bench/pt_bench_{args.engine}", "--api", api, "--seconds", str(args.seconds), "--scale", str(args.scale),
		       "--layout", args.layout, "--frame", str(args.frame)]
		if args.software:
			cmd.append("--software")
		if args.rules:
			cmd += ["--rules", args.rules, "--reloads", "20"]
		if args.no_draw:
			cmd.append("--no-draw")
		if args.play is not None:
			cmd = [*env, "build/bench/pt_play", "--api", api, "--bench", str(args.seconds), "--scale", str(args.scale),
			       "--frame", str(args.frame), "--zone", str(args.play), "--rom", str(rom)]
			if args.software:
				cmd.append("--software")
			if args.no_moments:
				cmd.append("--no-moments")
		elif rom:
			cmd += ["--zone", str(args.zone), "--rom", str(rom)]
		code, out, err = run_bounded(cmd, RUN_TIMEOUT, cwd=ROOT)
		if code is None:
			print(timed_out(api, RUN_TIMEOUT, err), file=sys.stderr)
			failed = True
			continue
		if code:
			print(f"{api}: {err.strip()}", file=sys.stderr)
			failed = True
			continue
		result = json.loads(out)
		speed = result["steps_per_second"] / DS_RATE
		scene = f", zone {result['zone']}: {result['triangles']} triangles" if result["zone"] >= 0 else ""
		if args.play is not None:
			scene = (f", pt_play from zone {result['zone']}: up to {result['triangles']} triangles, "
			         f"{result['loads']} scene loads, {result['stalls']} waited for (longest {result['longest_stall_ms']:.0f} ms), "
			         f"{result['people']} people, ended in zone {result['end'][0]}")
		print(f"{api:7} {result['device']}: {result['steps_per_second']:.0f} steps/s, {result['ms_per_step']:.3f} ms a "
		      f"step, {speed:.1f}x the DS (scale {result['scale']}, {result['layout']} screen, {result['frame']} a picture, "
		      f"{result['rules']} step{'' if result['drawn'] else ', not drawn'}{scene})")
		if args.rules:
			print(f"        reload and load: {result['reload_ms']:.2f} ms")
		if args.require is not None and speed < args.require:
			print(f"{api}: below {args.require}x", file=sys.stderr)
			failed = True
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
