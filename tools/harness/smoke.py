#!/usr/bin/env python3
"""Check the harness on a ROM: runs repeat, states round-trip, drawing does not change the game, and how fast.

Each check that compares runs boots its own process, so a pass also shows runs repeat across processes.
"""
import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/smoke.dst"


def child(rom: str, mode: str, frames: int, jit: bool) -> dict:
	nds = Nds(rom, jit=jit)
	out = {}
	t = time.perf_counter()
	if mode == "plain":
		nds.run(frames)
	elif mode == "render":
		nds.run(frames, render=frames)
	elif mode == "trace":
		# 64 regions of 64 bytes each frame: 4 KiB a frame, read inside the library.
		nds.run(frames, trace=[(0x02100000 + i * 0x1000, 64) for i in range(64)])
	elif mode == "state":
		nds.run(frames // 2)
		nds.save(STATE)
		nds.run(frames - frames // 2)
		out["first"] = nds.ram_hash()
		nds.load(STATE)
		nds.run(frames - frames // 2)
		out["second"] = nds.ram_hash()
	out["seconds"] = time.perf_counter() - t
	out["fps"] = (frames if mode != "state" else frames + frames - frames // 2) / out["seconds"]
	out["ram"] = nds.ram_hash()
	out["frame"] = nds.frame
	return out


def spawn(rom: str, mode: str, frames: int, jit: bool) -> dict:
	cmd = [sys.executable, "-I", __file__, rom, "--child", mode, "--frames", str(frames)]
	if not jit:
		cmd.append("--interpreter")
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		sys.exit(f"{mode} failed:\n{r.stderr[-2000:]}")
	return json.loads(next(l for l in r.stdout.splitlines() if l.startswith("RESULT "))[7:])


def main() -> None:
	ap = argparse.ArgumentParser()
	ap.add_argument("rom")
	ap.add_argument("--frames", type=int, default=1800)
	ap.add_argument("--child")
	ap.add_argument("--interpreter", action="store_true")
	a = ap.parse_args()
	jit = not a.interpreter
	if a.child:
		print("RESULT " + json.dumps(child(a.rom, a.child, a.frames, jit)), flush=True)
		return
	runs = {}
	for m in ("plain", "render", "trace", "state"):
		runs[m] = spawn(a.rom, m, a.frames, jit)
	runs["plain again"] = spawn(a.rom, "plain", a.frames, jit)
	ok = True

	def check(name: str, good: bool) -> None:
		nonlocal ok
		ok &= good
		print(f"{'ok  ' if good else 'FAIL'} {name}")

	p = runs["plain"]
	check("two processes, same frames: same RAM", p["ram"] == runs["plain again"]["ram"])
	check("drawing every frame: same RAM as drawing none", p["ram"] == runs["render"]["ram"])
	check("tracing 4 KiB a frame: same RAM", p["ram"] == runs["trace"]["ram"])
	s = runs["state"]
	check("save, run, load, run: same RAM", s["first"] == s["second"])
	check("state run matches a plain run", s["first"] == p["ram"])
	mode = "JIT" if jit else "interpreter"
	print(f"{mode}, {a.frames} frames from boot:")
	for m in ("plain", "render", "trace"):
		r = runs[m]
		print(f"  {m:7} {r['fps']:7.0f} frames/s  ({r['fps'] / 59.8261:5.1f}x real time)")
	sys.exit(0 if ok else 1)


if __name__ == "__main__":
	main()
