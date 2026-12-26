"""Command 177, the Hall of Fame's records on a PC (docs/design/hall-records.md): the block is written into the game's
buffer as in script_fame_chunk.py, and the test-bed script's 73 is followed by 177 and a cry. The three entries' names
are made here. Checked, each case from a fresh load:
- the sounds and cries of its keys: a member and an entry cry, A and B sound, no other key does;
- 177 ends only with B, and the script goes on;
- with --ours FOLDER, the upper screen after the keys against our picture CASE.ppm there, pixel by pixel.
hall_records_test writes those pictures: `--chip FILE` writes the save chip it reads them from, and ends.
About 3 min. usage: run.sh hall_records.py ROM [--ours FOLDER] | hall_records.py --chip FILE
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_fame_chunk as fame  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, CRY = 177, 76
LETTER, END = 0x12B, 0xFFFF
ENTRY, DATE_AT, CHIP = 0x16C, 0x168, 0x80000
PLAY_SOUND = 0x02005748
CHOOSE, LEAVE = 0x5DC, 0x60E
FIRST, GAP, HELD = 200, 80, 3  # frames: 177's opening, between keys, and a key held
WIDTH, HEIGHT = 256, 192


def name(letters: int, first: int, size: int) -> list[int]:
	codes = [LETTER + first] * letters + [END]
	return codes + [0] * (size - len(codes))


def member(species, level, personality, trainer=7, form=0, letters=3, moves=(33, 110, 71, 75)) -> bytes:
	return struct.pack("<HBBII11H8H4HH", species, level, form, personality, trainer, *name(letters, species % 26, 11),
	                   *name(4, level % 26, 8), *moves, 0)


def entry(date: tuple[int, int, int], *members: bytes) -> bytes:
	return b"".join(members).ljust(DATE_AT, b"\0") + struct.pack("<HBB", *date)


ENTRIES = [
	entry((26, 1, 2), member(387, 50, 0x11), member(390, 51, 0xFE, letters=10, moves=(10, 0, 0, 0))),
	entry((26, 12, 31), member(393, 60, 0x11), member(201, 30, 0x11, form=5, moves=(237, 0, 0, 0)), member(479, 40, 0x11, form=2),
	      member(25, 100, 0xFE, moves=(84, 45, 0, 0)), member(150, 70, 0x11), member(130, 33, 0x11, trainer=7 ^ 0x11)),
	entry((27, 10, 9), member(1, 5, 0xFE, moves=(33, 45, 0, 0))),
]
SPECIES = [[387, 390], [393, 201, 479, 25, 150, 130], [1]]
# The keys of each case, and what is heard: a cry's species, or a sound. 1 opens every case.
CASES = {
	"open": ([], [1]),
	"moves": (["a"], [1, CHOOSE]),
	"older": (["left"], [1, 393]),
	**{f"older-{n}": (["left"] + ["down"] * n, [1, *SPECIES[1][:n + 1]]) for n in range(1, 6)},
	"older-moves": (["left", "a", "down"], [1, 393, CHOOSE, 201]),
	"last": (["up"], [1, 130]),
	"oldest": (["left", "left", "down"], [1, 393, 387, 390]),
	"newer": (["left", "left", "right"], [1, 393, 387, 393]),
	"past": (["up", "down"], [1, 130, 1]),
	"nothing": (["r", "select", "start"], [1]),
	"leave": (["b"], [1, LEAVE, CRY]),
}


def block() -> bytes:
	data = bytearray(fame.SIZE)
	for n, one in enumerate(ENTRIES):
		data[ENTRY * n:ENTRY * (n + 1)] = one
	struct.pack_into("<II", data, fame.RING_AT, len(ENTRIES), len(ENTRIES))
	footer = struct.pack("<IIIH", fame.MAGIC, 1, fame.SIZE, 0)
	return bytes(data) + footer + struct.pack("<H", fame.crc16(bytes(data) + footer))


def ran(nds: Nds, keys: list[str]) -> tuple[list[int], bytes]:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	heard, opened = [], []

	def on73(addr, n):
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(RECORDS, CRY, CRY, 0, 2))

	def put(register):
		return lambda addr, n: nds.write(nds.register(register), block())

	def hear(addr, n):
		if opened:
			heard.append(nds.register("r0"))

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RECORDS): lambda a, n: opened.append(1), fame.CHECK: put("r1"),
	         fame.READER: put("r0"), PLAY_SOUND: hear, sc.CRY: hear}
	for addr, fn in hooks.items():
		nds.hook("exec", addr, fn)
	nds.hold("a")
	nds.run(4)
	nds.hold()
	nds.run(FIRST - 4)
	for key in keys:
		nds.hold(key)
		nds.run(HELD)
		nds.hold()
		nds.run(GAP - HELD)
	nds.run(1, render=1)
	for addr in hooks:
		nds.hook("exec", addr, None)
	return heard, bytes(nds.screens())[:WIDTH * HEIGHT * 3]


def differ(game: bytes, ours: Path) -> int:
	picture = ours.read_bytes()[-WIDTH * HEIGHT * 3:]
	count = 0
	for i in range(WIDTH * HEIGHT):
		theirs = game[3 * i:3 * i + 3]
		mine = picture[3 * i:3 * i + 3]
		count += any(a >> 3 != b >> 3 for a, b in zip(theirs, mine))
	return count


def main() -> int:
	if sys.argv[1:2] == ["--chip"]:
		chip = bytearray(CHIP)
		chip[fame.COPY_A:fame.COPY_A + len(block())] = block()
		Path(sys.argv[2]).write_bytes(chip)
		return 0
	ours = Path(sys.argv[3]) if sys.argv[2:3] == ["--ours"] else None
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	bad = 0
	for case, (keys, expected) in CASES.items():
		heard, picture = ran(nds, keys)
		good = heard == expected
		text = f"heard {heard}" + ("" if good else f", not {expected}")
		if ours and case != "leave":
			count = differ(picture, ours / f"{case}.ppm")
			good = good and count == 0
			text += f"; {count} pixels differ"
		bad += not good
		print(f"{'ok ' if good else 'BAD'} {case}: {text}", flush=True)
	print(f"{len(CASES) - bad} of {len(CASES)}")
	return bad != 0


if __name__ == "__main__":
	sys.exit(main())
