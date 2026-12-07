#!/usr/bin/env python3
"""Checks the engine's fresh blocks (docs/re/new-game.md) against the game's. From title-jit.dst with an empty
battery, A at the title starts a new game; the game's "new game" step and the intro both begin at 0x021D0D80 (in
overlays 57 and 73), and at the second time it runs, before the intro writes anything, blocks 0 and 1 are read from
RAM. Block 0 is found by the Pokédex's mark (0xBEEFCAFE at +0x1328), as its address moves with the heap. Every byte
must equal pt_new_game's, but for the ranges drawn from the seed (new-game.md, Not built).

With title-jit.dst the game starts the new game at 2026-01-01 12:00:42: pt_new_game --clock 2026,1,1,12,0,42.
Prints the counts and the clock read; exits 1 on any difference. About 30 s without the JIT.
usage: run.sh tools/harness/title_new_game.py ROM ENGINE.bin
"""
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

BATTERY = ROOT / ".harness/battery/title_new_game"
START = 0x021D0D80
NEAR, MARK = 0x0227D000, bytes.fromhex("fecaefbe")
BLOCK0, BLOCK1_AT, BLOCK1 = 0xCF18, 0xCF2C, 0x121C8
SEEDED = [(0x3CF4, 4), (0x61B4, 0x1B8), (0x7F24, 8), (0x9BFC, 12), (0x9C34, 4)]


def main() -> int:
	rom, engine = sys.argv[1], Path(sys.argv[2]).read_bytes()
	shutil.rmtree(BATTERY, ignore_errors=True)
	n = Nds(rom, jit=False, battery=BATTERY)
	n.load(ROOT / ".harness/states/title-jit.dst")
	dumps = []

	def at(address: int, size: int) -> None:
		near = n.read(NEAR, 0x4000)
		base = NEAR + near.find(MARK) - 0x1328
		dumps.append((n.read(base, BLOCK0), n.read(base + BLOCK1_AT, BLOCK1)))

	n.hook("exec", START, at, 2)
	n.run(10)
	n.press("a", frames=10, release=0)
	for _ in range(60):
		if len(dumps) >= 2:
			break
		n.run(10)
	n.close()
	if len(dumps) < 2:
		print("the intro did not start")
		return 1
	block0, block1 = dumps[1]
	clock = struct.unpack_from("<7I", block0, 0x14)
	print(f"clock 20{clock[0]:02}-{clock[1]}-{clock[2]} {clock[4]}:{clock[5]:02}:{clock[6]:02}")
	skip = {i for start, size in SEEDED for i in range(start, start + size)}
	differ0 = [i for i in range(BLOCK0) if i not in skip and block0[i] != engine[i]]
	differ1 = [i for i in range(BLOCK1) if block1[i] != engine[BLOCK0 + i]]
	print(f"block 0: {len(differ0)} of {BLOCK0 - len(skip)} bytes differ {[hex(i) for i in differ0[:8]]}")
	print(f"block 1: {len(differ1)} of {BLOCK1} bytes differ {[hex(i) for i in differ1[:8]]}")
	return 1 if differ0 or differ1 else 0


if __name__ == "__main__":
	sys.exit(main())
