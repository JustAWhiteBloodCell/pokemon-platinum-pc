#!/usr/bin/env python3
"""Which copy of each save block the game loads (docs/re/saves.md, "Halves and blocks").

	save_halves.py ROM rule [--seed S] [--count N]   random footers against the rule (`pick`)
	save_halves.py ROM case "B0H0 B0H1 B1H0 B1H1"    one chip, a copy being FIRST,SECOND, FIRST,SECOND,bad or x (blank)
	save_halves.py ROM make DIR                      the chips of KNOWN as DIR/NAME.sav, for the engine to save over
	save_halves.py ROM load FILE...                  boots chips and prints what the game loaded

The copies are those of the p0 save (`.harness/battery/p0`) with their footers changed. The money tells block 0's
half (1000 + half) and the current box block 1's (5 + half). `rule` and `load` run one emulator a chip, in turn, about
6 seconds each. Run through tools/harness/run.sh. Prints numbers only."""
import argparse
import random
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from save_hall_block import crc16  # noqa: E402
import save_boot as sb  # noqa: E402

HARNESS = Path(__file__).resolve().parents[2] / ".harness"
HALF, CHIP = 0x40000, 0x80000
BLOCKS = ((0, 0xCF2C), (0xCF2C, 0x121E4))  # offset in the half, size
FOOTER, MAGIC = 0x14, 0x20060623
LAST = 0xFFFFFFFF
SAVE = 0x0227E19C          # the game's save object: + 0xC the next save writes both blocks, + 0x10 the load's result
BLOCK0, BLOCK1 = SAVE + 0x14, SAVE + 0x14 + 0xCF2C
MONEY = 0x7C
AGREES, DIFFERS = "as the rule", "NOT AS THE RULE"
WHOLE, OLDER, LOST = 0, 1, 2  # the load's result

KNOWN = {  # one of each way a chip can stand; the names are tests/save_halves_test.cpp's kinds
	"first_save": "x 1,1 x 1,1",
	"block0_again": "1,2 1,1 x 1,1",
	"block0_twice": "1,2 1,3 x 1,1",
	"boxes_changed": "2,3 1,2 2,2 1,1",
	"block0_unpaired": "2,3 1,2 2,2,bad 1,1",
	"block1_unpaired": "2,3,bad 1,2 2,2 1,1",
	"newest_bad": "1,2,bad 1,1 x 1,1",
	"crossed": "x 1,1 1,1 x",
	"wrapped": "0,1 4294967295,1 0,1 4294967295,1",
}


def later(a, b):
	"""Whether footer `a` comes after `b`: the first word, then the second, 0 after 0xFFFFFFFF."""
	for x, y in zip(a, b):
		if x != y:
			return x == 0 if {x, y} == {0, LAST} else x > y
	return False


def pick(copies):
	"""((block 0's half, block 1's), the load's result) by the rule, for [block][half] footers or None."""
	newest = []
	for lower, upper in copies:
		if lower is None and upper is None:
			return None, LOST
		newest.append(1 if lower is None or (upper is not None and later(upper, lower)) else 0)
	a, b = newest
	paired = copies[0][a][0] == copies[1][b][0]
	if None not in copies[0]:
		return ((a, b), WHOLE) if paired else ((1 - a, b), OLDER)
	if None not in copies[1]:
		b = b if paired else 1 - b
		return ((a, b), OLDER) if copies[0][a][0] == copies[1][b][0] else (None, LOST)
	return (a, b), WHOLE if a == b else OLDER


def footers(chip):
	"""A chip's [block][half] footers' first two words, None for a copy that is not valid."""
	out = []
	for block, (at, size) in enumerate(BLOCKS):
		pair = []
		for half in (0, 1):
			copy = chip[half * HALF + at:half * HALF + at + size]
			first, second, length, magic, number, crc = struct.unpack_from("<4I2H", copy, size - FOOTER)
			good = (length, magic, number) == (size, MAGIC, block) and crc == crc16(copy[:size - FOOTER])
			pair.append((first, second) if good else None)
		out.append(pair)
	return out


def make(case):
	"""The p0 save with the four copies `case` tells, DeSmuME's footer kept: without it the emulator takes no save."""
	source = next((HARNESS / "battery/p0/desmume").glob("*.dsv")).read_bytes()
	chip = bytearray(source)
	for index, words in enumerate(case.split()):
		block, half = divmod(index, 2)
		at, size = BLOCKS[block]
		start = half * HALF + at
		if words == "x":
			chip[start:start + size] = b"\xff" * size
			continue
		first, second, *bad = words.split(",")
		copy = bytearray(source[HALF + at:HALF + at + size])
		struct.pack_into("<I", copy, MONEY if block == 0 else 0, (1000 if block == 0 else 5) + half)
		struct.pack_into("<II", copy, size - FOOTER, int(first), int(second))
		struct.pack_into("<H", copy, size - 2, crc16(copy[:size - FOOTER]) ^ len(bad))
		chip[start:start + size] = copy
	return bytes(chip)


def boot(rom, chip):
	"""Boots a chip and continues: (what loaded as `pick` gives it, money, box, whether the load left the chip alone)."""
	folder = HARNESS / "battery" / "halves"
	shutil.rmtree(folder, ignore_errors=True)
	(folder / "desmume").mkdir(parents=True)
	file = folder / "desmume" / (Path(rom).stem + ".dsv")
	file.write_bytes(chip)
	n = Nds(rom, battery=str(folder))
	results = []
	for keys, frames in sb.STEPS:
		n.hold(*keys)
		n.run(frames)
		n.hold()
		results.append(n.u32(SAVE + 0x10))
	money, box = n.u32(BLOCK0 + MONEY), n.u32(BLOCK1)
	same = file.read_bytes()[:CHIP] == chip[:CHIP]
	return max(results), money, box, same


def run_one(rom, chip, name):
	"""Prints one chip's load beside the rule's; whether they agree."""
	want, result = pick(footers(chip))
	got, money, box, same = boot(rom, chip)
	agree = got == result
	if want is not None:
		loaded = [struct.unpack_from("<I", chip, half * HALF + at)[0]
		          for half, at in zip(want, (MONEY, BLOCKS[1][0]))]
		agree = agree and [money, box] == loaded
	print(f"{name}: {footers(chip)} rule {want} {result}; game {got} money {money} box {box} chip "
	      f"{'the same' if same else 'changed'}: {AGREES if agree else DIFFERS}", flush=True)
	return agree


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("rom")
	ap.add_argument("mode", choices=("rule", "case", "make", "load"))
	ap.add_argument("what", nargs="*")
	ap.add_argument("--seed", type=int, default=1)
	ap.add_argument("--count", type=int, default=20)
	a = ap.parse_args()
	if a.mode == "make":
		for name, case in KNOWN.items():
			Path(a.what[0], name + ".sav").write_bytes(make(case))
		return 0
	if a.mode == "case":
		return 0 if run_one(a.rom, make(a.what[0]), "case") else 1
	if a.mode == "load" and len(a.what) == 1:
		return 0 if run_one(a.rom, Path(a.what[0]).read_bytes(), Path(a.what[0]).stem) else 1
	if a.mode == "load":
		runs = [["load", file] for file in a.what]
	else:
		rng = random.Random(a.seed)
		copies = ["x", "3,3,bad"] + [f"{rng.randint(1, 3)},{rng.randint(1, 3)}" for _ in range(12)]
		runs = [["case", " ".join(rng.choice(copies) for _ in range(4))] for _ in range(a.count)]
	# One process a chip: the emulator starts from the same state each time. A run counts only by the line it prints.
	agreed = 0
	for run in runs:
		out = subprocess.run([sys.executable, "-I", __file__, a.rom, *run], capture_output=True, text=True, errors="replace")
		line = next((text for text in out.stdout.splitlines() if AGREES in text or DIFFERS in text), "no result")
		print(line, flush=True)
		agreed += line.endswith(AGREES)
	print(len(runs), "run,", agreed, "as the rule")
	return 0 if agreed == len(runs) else 1


if __name__ == "__main__":
	sys.exit(main())
