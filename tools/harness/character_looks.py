#!/usr/bin/env python3
"""Checks how looks outside the look table are made and drawn (docs/re/looks.md), from grass-jit.dst (Route 201).

Runs on a copy of the player's ROM, made in .harness/roms, in which four people of Route 201 that the saved flags hide
get other looks: person 2 look 102, person 12 look 116, and a person 5 look 100 with parameter 1. Their flags are
cleared in memory, so walking into the next town and back makes them from the copied events.

Boards: the route sign, look 94, is object record 3. The party screen's return reloads overlay 5 and makes the board
again from its tables; a write is made in the frame after the reload. Look 94's member in the board table set to 69
must give the picture of a sign record with look 91; its x offset set to 16.0 must move the sign 15 to 19 pixels
east, and its z offset set to 16.0 15 to 19 pixels down. The x offset written before the party screen must leave the
picture the control's, as the reload puts the ROM's values back. Writing looks 91 to 96 into the record must give six
pictures, and 94 the control's.

Variable looks: 101, 102 and 116 must be made with the values of variables 0x4020, 0x4021 and 0x402F; with the byte
at block 0 + 0x80 set to 1, the game writes 0 into 0x4020 on entering the route and 101 must be made with look 0.

Look 100: its record's work word must follow the state and kind of berry patch 1 (14 bytes a patch from RAM
0x02280274, kind then state): states 0 and 1 0xFFFF, 2 0x1000, 3 to 5 0x1001 + 3 (kind - 1) + state - 3.

Prints one line a case and exits 1 if any differs. About 30 s. usage: run.sh tools/harness/character_looks.py ROM
[--shots]
"""
import hashlib
import os
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/grass-jit.dst"
# Heap addresses of make_states.py's run (CPUE rev 0, JIT): the player's facing word, which object records follow,
# 0x128 bytes apart, a record's look 0x18 bytes before the next record's facing; the saved variables and flags
# (game-scripts.md); save block 0 (saves.md: money at +0x7C is 0x0227E22C).
PLAYER = 0x022A1A40
RECORD, ID, LOOK, WORK = 0x128, 0x08, 0x10, 0x108
VARIABLES = 0x0227EF5C
FLAGS = VARIABLES + 288 * 2
GENDER = 0x0227E1B0 + 0x80
# Overlay 5's board tables while the field runs (looks.md).
BOARD_MEMBERS, BOARD_OFFSETS = 0x02200230, 0x021FB51C
BERRIES, BERRY_SIZE = 0x02280274, 14
SIGN_RECORD = 3
SIGN_REGION = (0, 80, 64, 136)  # x0, y0, x1, y1 of the top screen around the sign while the menu is open
SIGN_SOUTH = (0, 80, 64, 176)  # the same, with room below for the z offset's move
BOARD_X, BOARD_Z = 4, 12  # in an offsets entry
FIELD_16 = 16 << 12  # 16.0 in 20.12
WALK = [(["left"], 72), ([], 4), (["down"], 232), ([], 4), (["up"], 232), ([], 4), (["left"], 40), ([], 30)]
# Route 201's people that the saved flags hide, by id, flag and tile: the look and parameter the copy gives them.
COPIED = {(6, 377, 105, 853): (101, 0), (2, 370, 112, 855): (102, 0), (12, 381, 112, 854): (116, 0),
          (5, 376, 105, 853): (100, 1)}


def record(r):
	return PLAYER - 0x28 + r * RECORD


def look_address(r):
	return record(r) + LOOK


def hold(nds, steps):
	for keys, frames in steps:
		nds.hold(*keys)
		nds.run(frames)
	nds.hold()


def copy_rom(path):
	"""The player's ROM with COPIED's looks, in .harness/roms (ignored by git); each person's event found by its id,
	flag and tile, once in the ROM."""
	rom = bytearray(Path(path).read_bytes())
	for (pid, flag, x, z), (look, parameter) in COPIED.items():
		pattern = re.compile(re.escape(struct.pack("<H", pid)) + b"..." + b"." * 3 + re.escape(struct.pack("<H", flag)) +
		                     b"." * 14 + re.escape(struct.pack("<HH", x, z)), re.S)
		found = [m.start() for m in pattern.finditer(rom)]
		if len(found) != 1:
			raise SystemExit(f"person {pid} with flag {flag}: {len(found)} events match, not 1")
		rom[found[0] + 2:found[0] + 4] = struct.pack("<H", look)
		rom[found[0] + 14:found[0] + 16] = struct.pack("<H", parameter)
	out = ROOT / ".harness/roms/looks.nds"
	out.parent.mkdir(exist_ok=True)
	out.write_bytes(rom)
	return out


def picture(nds, region=SIGN_REGION):
	rgb = nds.screens()
	x0, y0, x1, y1 = region
	return b"".join(rgb[(y * 256 + x0) * 3:(y * 256 + x1) * 3] for y in range(y0, y1))


def party_board(nds, look=None, patch=None, before=None, region=SIGN_REGION):
	"""The sign after the party screen; `before` runs before the party screen opens, `patch` in the frame after
	overlay 5 is loaded again."""
	nds.load(STATE)
	if look is not None:
		nds.w16(look_address(SIGN_RECORD), look)
	if before:
		before()
	member, z = BOARD_MEMBERS + 8 * 3 + 4, BOARD_OFFSETS + 16 * 3 + 12
	nds.w32(member, 0)  # look 94's; the reload puts the ROM's values back, its offsets the frame before
	hold(nds, [(["x"], 4), ([], 40), (["a"], 4), ([], 150), (["b"], 4)])
	for _ in range(400):
		if nds.u32(member) != 0:
			break
		nds.run(1)
	else:
		raise SystemExit("overlay 5 was not loaded again")
	if patch:
		patch()
	nds.run(200)
	nds.run(6, render=4)
	return picture(nds, region), nds


def shift(a, b, region=SIGN_REGION, down=False):
	"""How far right (or with `down`, down) the sign moved: the shift that maps most of the control's pixels that
	changed onto the other picture's."""
	x0, y0, x1, y1 = region
	width, height = x1 - x0, y1 - y0
	px = lambda p, x, y: p[(y * width + x) * 3:(y * width + x) * 3 + 3]
	changed = [(x, y) for y in range(height) for x in range(width) if px(a, x, y) != px(b, x, y)]
	best = None
	for d in range(0, 32):
		dx, dy = (0, d) if down else (d, 0)
		bad = sum(1 for x, y in changed
		          if x + dx >= width or y + dy >= height or px(a, x, y) != px(b, x + dx, y + dy))
		if changed and (best is None or bad < best[0]):
			best = (bad, d)
	return best[1] if best else 0


def walked(nds, gender=None, values=(), patches=()):
	nds.load(STATE)
	for (_, flag, _, _) in COPIED:
		at = FLAGS + flag // 8
		nds.write(at, bytes([nds.read(at, 1)[0] & ~(1 << flag % 8)]))
	if gender is not None:
		nds.write(GENDER, bytes([gender]))
	for variable, value in values:
		nds.w16(VARIABLES + 2 * (variable - 0x4000), value)
	for patch, kind, state in patches:
		nds.write(BERRIES + BERRY_SIZE * patch, bytes([kind, state]))
	hold(nds, WALK)
	return {(nds.u16(record(r) + ID), nds.u16(look_address(r))): r for r in range(1, 16)}


def berry_look(kind, state):
	return 0xFFFF if state < 2 else 0x1000 if state == 2 else 0x1001 + 3 * (kind - 1) + state - 3


def main():
	if len(sys.argv) < 2:
		print(__doc__)
		return 2
	shots = "--shots" in sys.argv
	nds = Nds(copy_rom(sys.argv[1]))
	failed = False

	def check(ok, line):
		nonlocal failed
		print(f"{line}: {'ok' if ok else 'differs'}", flush=True)
		failed |= not ok

	control, _ = party_board(nds)
	seen = {look: party_board(nds, look)[0] for look in range(91, 97)}
	check(len(set(seen.values())) == 6 and seen[94] == control, "boards 91-96 on the sign: six pictures, 94 as the control")
	swapped, _ = party_board(nds, patch=lambda: nds.w32(BOARD_MEMBERS + 8 * 3 + 4, 69))
	check(swapped == seen[91], "look 94 with member 69 in the board table: drawn as look 91")
	moved, _ = party_board(nds, patch=lambda: nds.w32(BOARD_OFFSETS + 16 * 3 + BOARD_X, FIELD_16))
	dx = shift(control, moved)
	check(15 <= dx <= 19, f"look 94's x offset 16.0: the sign {dx} pixels east")
	if shots:
		nds.screenshot(ROOT / ".harness/shots/look-board-moved.png")
	control_south, _ = party_board(nds, region=SIGN_SOUTH)
	south, _ = party_board(nds, patch=lambda: nds.w32(BOARD_OFFSETS + 16 * 3 + BOARD_Z, FIELD_16), region=SIGN_SOUTH)
	dy = shift(control_south, south, SIGN_SOUTH, down=True)
	check(15 <= dy <= 19, f"look 94's z offset 16.0: the sign {dy} pixels down")
	early, _ = party_board(nds, before=lambda: nds.w32(BOARD_OFFSETS + 16 * 3 + BOARD_X, FIELD_16))
	check(early == control, "look 94's x offset 16.0 written before the party screen: the control's picture")

	looks = walked(nds, values=((0x4021, 24), (0x402F, 6)))
	for pid, look, variable, want in ((6, 101, 0x4020, 97), (2, 102, 0x4021, 24), (12, 116, 0x402F, 6)):
		value = nds.u16(VARIABLES + 2 * (variable - 0x4000))
		check(value == want and (pid, want) in looks, f"look {look}: variable {variable:#x} = {value}, made with look {want}")
	looks = walked(nds, gender=1)
	check((6, 0) in looks and nds.u16(VARIABLES + 0x40) == 0, "look 101 with byte +0x80 1: 0x4020 = 0, made with look 0")

	for kind, state in ((9, 4), (1, 3), (64, 5), (9, 2), (9, 1), (9, 0)):
		looks = walked(nds, patches=((1, kind, state),))
		r = looks.get((5, 100))
		work = nds.u16(record(r) + WORK) if r else None
		check(work == berry_look(kind, state), f"look 100 on patch 1, kind {kind}, state {state}: work look "
		      + (f"{work:#x}" if work is not None else "none, no record"))
		if shots and kind == 9:
			nds.run(6, render=4)
			nds.screenshot(ROOT / f".harness/shots/look-100-state{state}.png")
	return 1 if failed else 0


if __name__ == "__main__":
	code = main()
	sys.stdout.flush()
	os._exit(code)  # the emulator's teardown may crash after pictures
