#!/usr/bin/env python3
"""Checks the naming screen's keys and cursor (docs/re/intro.md), from a new game with no battery save.

The run boots with the harness's fixed clock and an empty battery folder, takes NEW GAME, presses A through Rowan's
talk, takes "no info" from the info menu, touches the Poké Ball and presses A until the player's name buffer is empty,
then saves `.harness/states/intro-naming.dst` (made once; later runs start there). Claims checked:

- The name buffer at 0x022DFA60: seven u16 slots of 0x0001 (empty) and 0xFFFF after them.
- The live key grid at 0x022DF9C2 (6 rows of 13 u16; row 0 the buttons) holds the ARM9 rows that intro.md lists, for
  each page; a page is taken from its tab on the button row.
- The cursor (x at 0x022DF9A4, y at 0x022DF9A8) after each press of the sequences in CURSOR, as
  tests/naming_screen_test.cpp's rules give them: the first press only shows it; key rows wrap over 13 columns; on the
  button row Right and Left go by item and pass the gap (columns 6-7); Up and Down pass the button row under the gap.
- Typing: A types the key under the cursor into the next slot, B and BACK delete the last letter (its slot becomes
  0xFFFF), the seventh letter puts the cursor on OK, a space key types 0x1DE.
- SELECT (keypad bit 2) shows the next page; START (bit 3) puts the cursor on OK.

- With ENGINE_BOX, a picture from `pt_play --message 422,0,0 --picture ENGINE_BOX`: the game's top screen rows 144-191
  are the same picture in every pixel the engine draws (magenta is clear), at 5 bits a colour, but for two small sprites
  at tiles 26-28, rows 19-22.

Prints one line a claim and exits 1 if any differs. About a minute the first time, then 20 s.
usage: run.sh tools/harness/intro_naming.py ROM [ENGINE_BOX]
"""
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from message_frame import read_ppm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/intro-naming.dst"
BATTERY = ROOT / ".harness/battery/intro_naming"
BUF, X, Y, GRID = 0x022DFA60, 0x022DF9A4, 0x022DF9A8, 0x022DF9C2
ROWS = [[0x020F261C, 0x020F2638, 0x020F2654, 0x020F25C8, 0x020F2600],
        [0x020F268C, 0x020F26A8, 0x020F27F8, 0x020F26FC, 0x020F27C0],
        [0x020F2734, 0x020F276C, 0x020F2788, 0x020F27A4, 0x020F27DC]]
SELECT, START = 1 << 2, 1 << 3

# (presses, cursor (x, y) after each)
CURSOR = [
	("up up right right right right right right down up left left left down down down down down down left left right",
	 [(0, 1), (0, 0), (2, 0), (4, 0), (8, 0), (11, 0), (0, 0), (2, 0), (2, 1), (2, 0), (1, 0), (12, 0), (10, 0),
	  (10, 1), (10, 2), (10, 3), (10, 4), (10, 5), (10, 0), (5, 0), (3, 0), (4, 0)]),
	("a " + "right " * 13 + "left",
	 [(0, 1)] + [(c % 13, 1) for c in range(1, 14)] + [(12, 1)]),
	("a right right right right right right up", [(0, 1)] + [(c, 1) for c in range(1, 7)] + [(6, 5)]),
	("a " + "right " * 7 + "up down", [(0, 1)] + [(c, 1) for c in range(1, 8)] + [(7, 5), (7, 1)]),
]


def arm9_rows(rom: bytes):
	off, _, ram, size = struct.unpack_from("<4I", rom, 0x20)
	return [[list(struct.unpack_from("<13H", rom, off + a - ram)) for a in page] for page in ROWS]


def make_state(rom_path: str) -> Nds:
	shutil.rmtree(BATTERY, ignore_errors=True)
	n = Nds(rom_path, battery=BATTERY)
	n.run(1995)
	n.press("a", frames=10, release=300)  # the title
	n.press("a", frames=10, release=10)   # NEW GAME
	for _ in range(19):
		n.run(90)
		n.press("a", frames=4, release=4)
	n.run(60)
	for key in ("down", "down", "a"):  # the info menu's last entry: no info
		n.press(key, frames=4, release=20)
	for _ in range(8):
		n.run(90)
		n.press("a", frames=4, release=4)
	n.run(240)
	n.touch(128, 96)  # the Poké Ball on the bottom screen
	n.run(10)
	n.touch(None)
	for k in range(80):
		n.run(60)
		if all(n.u16(BUF + 2 * i) == 1 for i in range(7)):
			break
		if k % 2 == 1:
			n.press("a", frames=4, release=4)
	n.run(120)
	n.save(str(STATE))
	return n


def press(n: Nds, key) -> None:
	if isinstance(key, int):
		n.lib.desmume_input_keypad_update(key)
		n.run(4)
		n.lib.desmume_input_keypad_update(0)
		n.run(40)
	else:
		n.press(key, frames=4, release=40)


def main() -> int:
	if len(sys.argv) not in (2, 3):
		print(__doc__)
		return 2
	rom = Path(sys.argv[1]).read_bytes()
	rows = arm9_rows(rom)
	n = Nds(sys.argv[1], battery=BATTERY) if STATE.exists() else make_state(sys.argv[1])
	failures = 0

	def check(ok, line):
		nonlocal failures
		print(("ok   " if ok else "FAIL ") + line)
		failures += not ok

	def fresh():
		n.load(str(STATE))
		n.run(60)

	def buf(k=8):
		return [n.u16(BUF + 2 * i) for i in range(k)]

	def grid(r):
		return [n.u16(GRID + 26 * r + 2 * c) for c in range(13)]

	fresh()
	check(buf() == [1] * 7 + [0xFFFF], f"empty name buffer: {[hex(v) for v in buf()]}")
	for page, tab_rights in enumerate((0, 1, 2)):
		fresh()
		for key in ["up", "up"] + ["right"] * tab_rights + ["a"]:
			press(n, key)
		got = [grid(r) for r in range(1, 6)]
		check(got == rows[page], f"page {page}'s keys are its ARM9 rows")
	for keys, want in CURSOR:
		fresh()
		got = []
		for key in keys.split():
			press(n, key)
			got.append((n.u32(X), n.u32(Y)))
		check(got == want, f"cursor after '{keys[:40]}...': {got if got != want else 'as predicted'}")

	fresh()
	for key in ("a", "a", "right", "right", "a", "down", "down", "down", "a"):
		press(n, key)
	check(buf(3) == [rows[0][0][0], rows[0][0][2], 0x1DE], f"typed A, C and a space: {[hex(v) for v in buf(3)]}")
	press(n, "b")
	check(buf(3) == [rows[0][0][0], rows[0][0][2], 0xFFFF], "B deletes the last letter")
	press(n, SELECT)
	check(grid(1) == rows[1][0], "SELECT shows the next page")
	press(n, START)
	check((n.u32(X), n.u32(Y)) == (12, 0), "START puts the cursor on OK")
	press(n, "left")
	press(n, "a")
	check(buf(2) == [rows[0][0][0], 0xFFFF], "BACK deletes the last letter")
	fresh()
	for _ in range(8):
		press(n, "a")
	check(buf(7) == [rows[0][0][0]] * 7 and (n.u32(X), n.u32(Y)) == (12, 0), "the seventh letter puts the cursor on OK")

	if len(sys.argv) == 3:
		fresh()
		n.run(1, render=1)
		top = n.screens()[:256 * 192 * 3]
		box = read_ppm(sys.argv[2])
		differ = [(x, y) for (x, y), c in box.items() if c != (255, 0, 255) and not (208 <= x < 232 and 8 <= y < 40)
		          and tuple(v >> 3 for v in c) != tuple(v >> 3 for v in top[3 * ((144 + y) * 256 + x):3 * ((144 + y) * 256 + x) + 3])]
		check(not differ, f"the prompt box matches the engine's: {len(differ)} pixels differ")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
