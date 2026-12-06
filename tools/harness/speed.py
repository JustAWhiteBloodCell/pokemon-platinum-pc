#!/usr/bin/env python3
"""Harness speed in the overworld and in a battle, from the states make_states.py writes (docs/harness.md).

    tools/harness/run.sh tools/harness/speed.py ROM [--frames 3000]

Overworld: the grass state, walking left and right along the grass (inputs held as a player would). Battle: the
battle state, pressing A every half second, so the battle plays its moves and animations. Each run is its own
process (one emulator per process), JIT with nothing drawn, JIT with every frame drawn, and the interpreter.
Run it on an otherwise idle machine: other processes make the numbers low.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

FPS = 59.8261
CASES = {"overworld": "grass-jit.dst", "battle": "battle-jit.dst"}
MODES = {"jit": (True, 0), "jit, drawn": (True, 1), "interpreter": (False, 0)}


def child(rom: str, case: str, mode: str, frames: int) -> dict:
	jit, drawn = MODES[mode]
	n = Nds(rom, jit=jit)
	# A state records its CPU mode only by its name; an interpreter run from a JIT state is fine for timing.
	n.load(ROOT / ".harness/states" / CASES[case])
	chunk = 30
	t = time.perf_counter()
	for i in range(frames // chunk):
		if case == "overworld":
			n.hold("right" if (i // 4) % 2 == 0 else "left")
		else:
			if i % 2 == 0:
				n.hold("a")
			else:
				n.hold()
		n.run(chunk, render=chunk if drawn else 0)
	seconds = time.perf_counter() - t
	return {"fps": frames // chunk * chunk / seconds}


def main() -> None:
	ap = argparse.ArgumentParser()
	ap.add_argument("rom")
	ap.add_argument("--frames", type=int, default=3000)
	ap.add_argument("--child", nargs=2)
	a = ap.parse_args()
	if a.child:
		print("RESULT " + json.dumps(child(a.rom, a.child[0], a.child[1], a.frames)), flush=True)
		return
	for case in CASES:
		for mode in MODES:
			r = subprocess.run([sys.executable, "-I", __file__, a.rom, "--frames", str(a.frames), "--child", case, mode],
			                   capture_output=True, text=True)
			if r.returncode:
				sys.exit(f"{case}, {mode} failed:\n{r.stderr[-2000:]}")
			fps = json.loads(next(l for l in r.stdout.splitlines() if l.startswith("RESULT "))[7:])["fps"]
			print(f"{case:9} {mode:11} {fps:6.0f} frames/s  {fps / FPS:5.1f}x real time", flush=True)


if __name__ == "__main__":
	main()
