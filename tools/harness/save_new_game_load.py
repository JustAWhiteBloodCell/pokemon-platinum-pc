#!/usr/bin/env python3
"""Boot a new game's save that the engine wrote, continue it, and compare what the game loaded with the file
(docs/re/saves.md, Saving from play).

	save_new_game_load.py ROM DSV

	pt_new_save ROM build/check-sdk/new.sav --name AB --girl --down 40   (the field runs 40 frames before the save)

DSV is a battery file play wrote (pt_new_save writes one). A raw 512 KB chip, as the engine writes it, gets
DeSmuME's footer from the field_timing battery (the same game's), so that DeSmuME does not guess the chip's kind. It
is put in a new battery folder under .harness/battery/load/, named after the file, and booted as save_boot.py does: title, CONTINUE. Then block 0 and block
1 in RAM are compared with the file's newer half, section by section (the sections' sizes and offsets are
new-game.md's), and the player's zone, tile, name, trainer id and money are printed. A section that differs prints
its first differing offsets. The game rewrites section 0 when the console's MAC or birthday is not the file's, and
counts play time; both are named, not failed. Fails when the game does not reach the field (no CONTINUE, or the zone
is 0) or when any other section differs.
About 1 min. Run through tools/harness/run.sh."""
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from battle_force import tile  # noqa: E402
import save_boot as sb  # noqa: E402
from save_load import newer  # noqa: E402

FOLDER = Path(__file__).resolve().parents[2] / ".harness" / "battery" / "load"
FOOTED = FOLDER.parent / "field_timing" / "desmume"  # a battery DeSmuME wrote, with its footer
CHIP = 0x80000
FIELD_WAIT = 600  # frames past save_boot.py's steps, for the field to fade in
RAM, RAM_SIZE = 0x02000000, 0x400000
PROFILE, PROFILE_SIZE = 0x68, 0x18  # name, trainer id and money: block 0's own bytes to find it by (saves.md)
BLOCK1_AT = 0xCF2C  # block 1 follows block 0 in the game's buffer (new-game.md)
# Block 0's 37 sections, size each (new-game.md, saves.md): each takes its size rounded up to 4, plus 4.
SIZES = [0x5C, 0x2C, 0x590, 0x774, 0x3AC, 0x118, 0xA0, 0x324, 0x1E0, 0x880, 0x78C, 0x1400, 0x9B4, 0x20, 0x834,
         0x460, 0x320, 0x108, 0x460, 0x620, 0x1BC, 0x170, 0x3EC, 0x1628, 0x0E, 0x154, 0xF8, 0xBC8, 0xEA0, 0x8C0,
         0xFF8, 0x1328, 0x688, 0x28, 0x08, 0x40, 0x08]
BLOCK0_DATA, BLOCK1_DATA = 0xCF18, 0x121D0
PLAY_TIME = range(0x8A, 0x8E)  # section 1's play time (saves.md)
REWRITTEN = {0}  # section 0: the console's firmware and the clock


def sections():
	at = 0
	for i, size in enumerate(SIZES):
		yield i, at, size
		at += size + (4 - size % 4) + 4


def main() -> int:
	rom, dsv = sys.argv[1], sys.argv[2]
	data = Path(dsv).read_bytes()
	half = newer(data)
	folder = FOLDER / Path(dsv).stem  # one folder a file, so that runs side by side do not share it
	shutil.rmtree(folder, ignore_errors=True)
	(folder / "desmume").mkdir(parents=True)
	footer = b""
	if len(data) == CHIP:
		footed = next(FOOTED.glob("*.dsv")).read_bytes()
		footer = footed[CHIP:]
	(folder / "desmume" / (Path(rom).stem + ".dsv")).write_bytes(data + footer)
	n = Nds(rom, battery=str(folder))
	for keys, frames in sb.STEPS:
		n.hold(*keys)
		n.run(frames)
		n.hold()
	n.run(FIELD_WAIT)
	# Block 0's place in RAM moves with the heap from a cold boot; it is where the file's profile is.
	found = n.read(RAM, RAM_SIZE).find(half[PROFILE:PROFILE + PROFILE_SIZE])
	if found < 0:
		print("FAIL the file's profile is nowhere in RAM: the game did not load it")
		return 1
	buffer = RAM + found - PROFILE
	print("block 0 at", hex(buffer))
	block0 = n.read(buffer, BLOCK0_DATA)
	block1 = n.read(buffer + BLOCK1_AT, BLOCK1_DATA)
	name = struct.unpack_from("<8H", block0, 0x68)
	file_name = struct.unpack_from("<8H", half, 0x68)
	print("tile", *tile(n), "name", "the file's" if name == file_name else f"{name} not {file_name}",
	      "trainer id", hex(struct.unpack_from("<I", block0, 0x78)[0]),
	      "file", hex(struct.unpack_from("<I", half, 0x78)[0]), "money", struct.unpack_from("<I", block0, 0x7C)[0])
	failed = 0
	if name != file_name or block0[:BLOCK0_DATA] == bytes(BLOCK0_DATA):
		print("FAIL the game did not load the file")
		failed += 1
	for i, at, size in sections():
		got, want = block0[at:at + size], half[at:at + size]
		diff = [at + k for k in range(size) if got[k] != want[k]]
		if i == 1:
			diff = [d for d in diff if d not in PLAY_TIME]
		if not diff:
			continue
		named = i in REWRITTEN
		failed += not named
		print(f"{'note' if named else 'FAIL'} section {i} at {at:#06x}: {len(diff)} bytes differ, from",
		      *(hex(d) for d in diff[:8]))
	diff1 = [k for k in range(BLOCK1_DATA) if block1[k] != half[0xCF2C + k]]
	if diff1:
		failed += 1
		print(f"FAIL block 1: {len(diff1)} bytes differ, from", *(hex(d) for d in diff1[:8]))
	print("ok" if not failed else f"{failed} failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
