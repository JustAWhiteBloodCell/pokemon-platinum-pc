#!/usr/bin/env python3
"""Checks names in the field message box (docs/design/play.md, Talking; O35): which name a buffer command shows, and
that the engine draws it as the game does.

From message_pages.py's place below the rival's mother, before the press: the player's name in block 0 of the save
in RAM (0x0227E1B0, the profile's name at +0x68, saves.md) and a name at +0x27E8 are given names of our own codes,
PLAYER and RIVAL below. Her first page, bank 555's message 0, starts with a buffer command for buffer 1 and has one
for buffer 0 on its second line. Claims checked:

- The game's first page is the same picture in every pixel the engine draws as
  `pt_play --message 555,0,0 --buffer 0=12C,12D,12E --buffer 1=131,132,133,134,135 --picture ENGINE_BOX`
  (magenta and the page arrow's tiles left out, at 5 bits a colour): buffer 0 holds the player's name and buffer 1
  the name at +0x27E8, each drawn where its command stands. The state's own names are seven of one code, 0x12B, so
  a match shows the names written.

Prints one line a claim and exits 1 if any differs. About 15 s, without the JIT.
usage: run.sh tools/harness/message_names.py ROM ENGINE_BOX
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import message_frame as mf  # noqa: E402
import message_pages as mp  # noqa: E402

BLOCK0 = 0x0227E1B0
PLAYER_AT, RIVAL_AT = BLOCK0 + 0x68, BLOCK0 + 0x27E8
PLAYER = [0x12C, 0x12D, 0x12E]
RIVAL = [0x131, 0x132, 0x133, 0x134, 0x135]


def name(codes):
	return struct.pack(f"<{len(codes)}H", *codes) + b"\xff\xff" * (8 - len(codes))


def first_page(rom):
	nds = mp.below_rivals_mother(rom)
	nds.write(PLAYER_AT, name(PLAYER))
	nds.write(RIVAL_AT, name(RIVAL))
	nds.press("a")
	top = mp.settle(nds)
	nds.close()
	return top


def differing(engine, top):
	compared, differ = 0, []
	for y in range(48):
		for x in range(256):
			shown = engine.get((x, y))
			if shown is None or shown == (255, 0, 255) or (x // 8 >= 30 and 3 <= y // 8 <= 4):
				continue
			compared += 1
			if tuple(c >> 3 for c in shown) != tuple(c >> 3 for c in mp.pixel(top, x, 144 + y)):
				differ.append((x, y))
	return compared, differ


def main() -> int:
	if len(sys.argv) != 3:
		print(__doc__)
		return 2
	engine = mf.read_ppm(sys.argv[2])
	failed = False

	def check(ok, line):
		nonlocal failed
		print(f"{line}: {'ok' if ok else 'differs'}", flush=True)
		failed |= not ok

	named = first_page(sys.argv[1])
	compared, differ = differing(engine, named)
	check(mp.boxed(named) and compared > 10_000 and not differ,
		  f"the engine's first page, buffer 0 the player's name and 1 the name at +0x27E8, against the game's: "
		  f"{compared} pixels compared, {len(differ)} differ {differ[:4]}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
