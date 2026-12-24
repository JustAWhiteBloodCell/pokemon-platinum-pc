#!/usr/bin/env python3
"""Boot a battery save the engine wrote, continue it, and print what the game loaded (docs/re/saves.md, "Writing").

	save_load.py ROM DSV [--battle] [--party] [--records] [--frontier] [--sections]

DSV is copied into a new battery folder under .harness/battery/load/. The run boots it as save_boot.py does, then
prints the player's tile and facing, the money, the badges, variable 0x411F, the byte of flags 2904-2911 and the
first eight slots of the Items pocket, from RAM. With --records also the game records section and the Fashion Case:
whether each is the file's byte for byte, whether the records' checksum holds, the score (record 1), record 5, the
count of accessory 3 and the backdrop bytes. With --frontier also save section 23 (the Battle Frontier, block 0 +
0x68E0): whether it is the file's byte for byte, records 4, 0x0B, 0x23, 0x47 and 0x4B, and its bytes at + 0x1618,
+ 0x161C, + 0x1620 and + 0x1624. With --sections how many bytes of each of the 38 sections differ from the file's.
With --battle it then starts a wild battle in the grass as
save_party.py does and prints the player's battler: species, level, moves and PP. Prints numbers only.
Run through tools/harness/run.sh."""
import argparse
import struct
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds, lcg_draws  # noqa: E402
from battle_force import BATTLERS, tile  # noqa: E402
from card_picture import RECORDS, RECORDS_SIZE, crypt  # noqa: E402
import save_boot as sb  # noqa: E402
from save_halves import BLOCKS, HALF, footers, pick  # noqa: E402
import battle_turns as bt  # noqa: E402

FOLDER = Path(__file__).resolve().parents[2] / ".harness" / "battery" / "load"
BLOCK0 = 0x0227E1B0        # block 0's copy in RAM (saves.md)
BLOCK1 = 0x0228B0DC        # block 1's (saves.md, Boxes)
SECTIONS = 38              # and the game's table of them, 16 bytes each, the offset in the block first (saves.md, Sections)
TABLE = BLOCK0 - 0x14 + 0x2002C
FACING = 0x022A1A18 + 0x28  # the player's record's facing (saves.md, fa)
FASHION, FASHION_SIZE = 0x4E38, 0x40  # the Fashion Case in block 0 (saves.md, The Fashion Case)
FRONTIER, FRONTIER_SIZE = 0x68E0, 0x1630  # section 23 in block 0 (saves.md)


def newer(data: bytes) -> bytes:
	"""The blocks the game loads, one after the other: each from its own half (save_halves.py, `pick`)."""
	halves, _ = pick(footers(data))
	return b"".join(data[half * HALF + at:half * HALF + at + size] for half, (at, size) in zip(halves, BLOCKS))


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("rom")
	ap.add_argument("dsv")
	ap.add_argument("--battle", action="store_true")
	ap.add_argument("--party", action="store_true", help="also each party entry: its species, whether its checksum "
	                "holds, and whether its bytes are the file's; and the Pokédex's caught and seen counts")
	ap.add_argument("--records", action="store_true")
	ap.add_argument("--frontier", action="store_true")
	ap.add_argument("--sections", action="store_true")
	a = ap.parse_args()
	shutil.rmtree(FOLDER, ignore_errors=True)
	(FOLDER / "desmume").mkdir(parents=True)
	shutil.copy(a.dsv, FOLDER / "desmume" / (Path(a.rom).stem + ".dsv"))
	n = Nds(a.rom, battery=str(FOLDER))
	for keys, frames in sb.STEPS:
		n.hold(*keys)
		n.run(frames)
		n.hold()
	print("tile", *tile(n), "facing", n.u32(FACING))
	print("money", n.u32(BLOCK0 + 0x7C), "badges", n.read(BLOCK0 + 0x82, 1)[0])
	print("var 0x411F", n.u16(BLOCK0 + 0xDAC + 2 * 0x11F), "flags 2904-2911", n.read(BLOCK0 + 0xFEC + 363, 1)[0])
	print("items", *(f"{n.u16(BLOCK0 + 0x630 + 4 * i)}x{n.u16(BLOCK0 + 0x632 + 4 * i)}" for i in range(8)))
	if a.sections:
		blocks = newer(Path(a.dsv).read_bytes())
		starts = [n.u32(TABLE + 16 * i) for i in range(SECTIONS - 1)]
		ends = [*starts[1:], BLOCK1 - BLOCK0 - 0x14]
		places = [*zip(starts, ends), (BLOCK1 - BLOCK0, len(blocks) - 0x14)]
		differ = [sum(x != y for x, y in zip(n.read(BLOCK0 + start, end - start), blocks[start:end])) for start, end in places]
		print("sections the file's", *(i for i, count in enumerate(differ) if count == 0))
		print("sections changed", *(f"{i}:{count}" for i, count in enumerate(differ) if count))
	if a.party:
		half = newer(Path(a.dsv).read_bytes())
		count = n.u32(BLOCK0 + 0x9C)
		print("party", count)
		for i in range(count):
			raw = n.read(BLOCK0 + 0xA0 + 236 * i, 236)
			pid, _, ck = struct.unpack_from("<IHH", raw, 0)
			plain = bt.crypt(list(struct.unpack_from("<64H", raw, 8)), ck)
			order = bt.ORDERS[(pid >> 13 & 31) % 24]
			species = plain[16 * order.index("A")]
			print("entry", i, "species", species, "checksum", "holds" if sum(plain) & 0xFFFF == ck else "fails",
			      "file", "same" if raw == half[0xA0 + 236 * i:0xA0 + 236 * (i + 1)] else "differs")
		boxes = n.read(BLOCK1 + 4, 18 * 0xFF0)
		file_boxes = half[0xCF2C + 4:0xCF2C + 4 + 18 * 0xFF0]
		print("box slots the file's", sum(1 for k in range(540) if boxes[(k // 30) * 0xFF0 + (k % 30) * 0x88:][:0x88]
		                                  == file_boxes[(k // 30) * 0xFF0 + (k % 30) * 0x88:][:0x88]), "of 540")
		dex = n.read(BLOCK0 + 0x132C, 0x80)
		print("dex caught", sum(bin(b).count("1") for b in dex[:0x40]), "seen", sum(bin(b).count("1") for b in dex[0x40:]))
	if a.records:
		half = newer(Path(a.dsv).read_bytes())
		raw = n.read(BLOCK0 + RECORDS, RECORDS_SIZE)
		case = n.read(BLOCK0 + FASHION, FASHION_SIZE)
		plain = bytearray(raw)
		crypt(plain, struct.unpack_from("<I", plain, 0x1B8)[0])
		print("records file", "same" if raw == half[RECORDS:RECORDS + RECORDS_SIZE] else "differs",
		      "checksum", "holds" if sum(plain[4:0x1B8]) & 0xFFFF == struct.unpack_from("<H", raw, 0x1B8)[0] else "fails",
		      "score", struct.unpack_from("<I", plain, 4)[0], "record 5", struct.unpack_from("<I", plain, 20)[0])
		print("case file", "same" if case == half[FASHION:FASHION + FASHION_SIZE] else "differs",
		      "accessory 3", case[1] >> 4, "backdrops", *case[0x28:0x3A])
	if a.frontier:
		half = newer(Path(a.dsv).read_bytes())
		raw = n.read(BLOCK0 + FRONTIER, FRONTIER_SIZE)
		print("frontier file", "same" if raw == half[FRONTIER:FRONTIER + FRONTIER_SIZE] else "differs",
		      "records", *(struct.unpack_from("<H", raw, 2 * i)[0] for i in (4, 0x0B, 0x23, 0x47, 0x4B)),
		      "bits", *(hex(raw[o]) for o in (0x1618, 0x161C, 0x1620, 0x1624)))
	if a.battle:
		# Counter at 5, the quiet seed for the step's own draws, then a seed that starts a battle (battle_wild.py).
		n.write(0x0229F9F0, bytes([5]))
		n.pin_rng(0x12345678)
		n.hold("right")
		x = tile(n)[0]
		for _ in range(30):
			n.run(1)
			if lcg_draws(0x12345678, n.u32(0x021BFB14), 10) == 3:
				break
		n.pin_rng(0xD7210DFF)
		for _ in range(60):
			n.run(1)
			if tile(n)[0] != x:
				break
		n.hold()
		n.run(400)
		b = n.read(BATTLERS, 0x40)
		u16 = lambda o: b[o] | b[o + 1] << 8  # noqa: E731
		print("battler species", u16(0), "level", b[0x34], "moves", *(u16(0xC + 2 * i) for i in range(4)),
		      "pp", *b[0x2C:0x30])
	n.close()
	return 0


if __name__ == "__main__":
	sys.exit(main())
