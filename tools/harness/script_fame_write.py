"""Command 176's Hall of Fame entry (script-commands/100-199.md, Command 176; saves.md, The Hall of Fame), from the
house state of script_commands.py, whose party is empty: as the test-bed script's 73 starts, the script after it is
rewritten to give the party a Pokémon of 387 at level 5, an egg of 390, and 390 at level 7 (`150 387 5 0 0x800C`,
`151 390 11`, `150 390 7 0 0x800C`), maybe set flag 0x964 (an earlier clear), then 176. A is pressed every 30 frames
from frame 400 to end the Hall of Fame scene. As script_fame_chunk.py does, a case's copy is written over the game's
buffer as the footer check (0x020253E0) starts during the load, and again as the add (0x0202DFA8, r0 the block)
starts unless it is a first clear, as the loader reads the chosen copy from the card once more after the checks
(and on a first clear the block is cleared before the add); the check's buffer (r1) is
kept, and once the write (0x02024458) starts the copies are no longer written. The buffer is read as the write starts (the entry added), and
its footer 60 frames later (the copies written); flags 0x964 and 0x966 and record 0x49 are read as 176 starts and
at the end of its frame. Checked, each from a fresh load:
- in 176's frame flags 0x964 and 0x966 are set and record 0x49 counts one more;
- first clear (flag 0x964 clear), with a copy of count 7 at ring position 3 given: the block was cleared, so entry 0
  holds 387 (level 5) and then 390 (level 7), the egg left out and the other four records 0; position 1, count 1;
- the entry's date is the clock's, its year from 2000, and a first clear puts the clock's seconds since 2000 in block 0
  + 0x3C, where a later one leaves the 0 it had;
- flag 0x964 set, the copy of count 7 at position 3 and counter 4: entry 3 is the party's, position 4, count 8, and
  the footer's counter 5 (the loaded copy's and 1), its magic, size, id 0 and CRC as script_fame_chunk.py makes them;
- flag 0x964 set, position 29 and count 40: entry 29 is written and position wraps to 0, count 41;
- flag 0x964 set, count 9,999: no entry is written, and the position and count stay;
- by the write the main save holds the clear: bit 0 of the profile's byte + 0x1D (block 0 + 0x85), section 6's record
  3 (block 0 + 0x12BC) (415, 0xFFFFFFFF, 4, 6, 0) and record 4 (+ 0x12D0) (411, 0xFFFFFFFF, 116, 886, 1), and ribbon
  field 25 (section A + 0x1C bit 0) on the two members that are not eggs, not on the egg.
The explainer named the routines and the layout. About 4 min. usage: run.sh script_fame_write.py ROM
"""
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_fame_chunk as fc  # noqa: E402
import script_records as sr  # noqa: E402
import script_ribbon_give as rg  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GAME_CLEAR, FAME_FLAG, CHAMPION_FLAG, SET_FLAG, CLEARS = 176, 0x964, 0x966, 30, 0x49
WRITE, ADD = 0x02024458, 0x0202DFA8
ENTRY, RECORD = 0x16C, 0x3C
BLOCK0 = 0x0227E1B0  # block 0 in RAM, as script_coins.py finds it
FAME_TIME, DATE_AT, Y2000 = 0x3C, 0x168, 946684800
PROFILE_FLAGS, RETURN_POINT, ESCAPE_POINT, CLEAR_RIBBON = 0x85, 0x12BC, 0x12D0, 25
PRESS_FROM, PRESS_EVERY, LONGEST, AFTER = 400, 30, 4000, 60


def chunk(count: int, counter: int, ring: int) -> bytes:
	data = bytearray(fc.SIZE)
	struct.pack_into("<II", data, fc.RING_AT, ring, count)
	footer = struct.pack("<IIIH", fc.MAGIC, counter, fc.SIZE, 0)
	return bytes(data) + footer + struct.pack("<H", fc.crc16(bytes(data) + footer))


def ran(nds: Nds, flag: bool, copy: bytes | None) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	frame, got = [0], {}

	def on73(addr, n):
		party = words(150, 387, 5, 0, 0x800C) + words(151, 390, 11) + words(150, 390, 7, 0, 0x800C)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, party + (words(SET_FLAG, FAME_FLAG) if flag else b"") +
		          words(GAME_CLEAR) + words(2))

	def check(addr, n):
		if "write" in got:
			return
		got["buffer"] = nds.register("r1")
		if copy is not None:
			nds.write(got["buffer"], copy)

	def add(addr, n):
		# The loader reads the chosen copy from the card once more after the checks; the add (r0 the block) gets the
		# case's copy again, but for a first clear, whose block the caller has cleared by then.
		if copy is not None and flag and "write" not in got:
			nds.write(nds.register("r0"), copy[:fc.SIZE])

	def write(addr, n):
		if "write" not in got and "buffer" in got:
			got["write"] = frame[0]
			got["block"] = nds.read(got["buffer"], fc.SIZE)
			got["time"] = struct.unpack("<Q", nds.read(BLOCK0 + FAME_TIME, 8))[0]
			got["profile"] = nds.u8(BLOCK0 + PROFILE_FLAGS)
			got["points"] = [struct.unpack("<5I", nds.read(BLOCK0 + at, 20)) for at in (RETURN_POINT, ESCAPE_POINT)]
			got["ribbons"] = [CLEAR_RIBBON in rg.ribbons(rg.sections(nds, slot)) for slot in range(3)]

	def marks():
		return [bool(nds.u8(sc.flag(n)[0]) & sc.flag(n)[1]) for n in (FAME_FLAG, CHAMPION_FLAG)], sr.record(nds, CLEARS)

	def clear(addr, n):
		got.setdefault("176", (frame[0], marks()))

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, GAME_CLEAR): clear, fc.CHECK: check, ADD: add, WRITE: write}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(LONGEST):
		frame[0] = f
		if f == 4:
			nds.hold()
		if f >= PRESS_FROM and f % PRESS_EVERY == 0:
			nds.hold("a")
		if f >= PRESS_FROM and f % PRESS_EVERY == 2:
			nds.hold()
		nds.run(1)
		if "176" in got and got["176"][0] == f:
			got["after176"] = marks()
		if "write" in got and f == got["write"] + AFTER:
			got["footer"] = nds.read(got["buffer"] + fc.SIZE, 16)
			break
	for a in hooks:
		nds.hook("exec", a, None)
	return got


def records(block: bytes, entry: int) -> list[tuple[int, int]]:
	base = ENTRY * entry
	return [struct.unpack_from("<HB", block, base + RECORD * k) for k in range(6)]


def ring(block: bytes) -> tuple[int, int]:
	return struct.unpack_from("<II", block, fc.RING_AT)


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	failed = 0

	def check(name, ok, got):
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	party = [(387, 5), (390, 7)] + [(0, 0)] * 4
	g = ran(nds, False, chunk(7, 4, 3))
	b = g.get("block", bytes(fc.SIZE))
	before, after = g.get("176", (0, ([None] * 2, None)))[1], g.get("after176", ([None] * 2, None))
	check("176's frame: flags 0x964 and 0x966 set, record 0x49 one more", before[0] == [False, False] and
	      after[0] == [True, True] and after[1] == before[1] + 1, (before, after))
	check("first clear: cleared, entry 0 the party without the egg", records(b, 0) == party and ring(b) == (1, 1),
	      (records(b, 0), ring(b), records(b, 3)[0]))
	check("the save holds the clear: the mark, the two points and the ribbons",
	      (g.get("profile", 0) & 1, g.get("points"), g.get("ribbons")) ==
	      (1, [(415, 0xFFFFFFFF, 4, 6, 0), (411, 0xFFFFFFFF, 116, 886, 1)], [True, False, True]),
	      (g.get("profile"), g.get("points"), g.get("ribbons")))
	when = time.gmtime(g.get("time", 0) + Y2000)
	date = struct.unpack_from("<HBB", b, DATE_AT)
	check("first clear: the entry's date, and its time in the save", date == (when.tm_year - 2000, when.tm_mon, when.tm_mday)
	      and g.get("time", 0) > 0, (date, time.strftime("%F %T", when)))
	g = ran(nds, True, chunk(7, 4, 3))
	check("a later clear leaves the time", g.get("time") == 0, g.get("time"))
	b, foot = g.get("block", bytes(fc.SIZE)), g.get("footer", bytes(16))
	magic, counter, size, block_id, crc = struct.unpack("<IIIHH", foot)
	whole = b + foot[:14]
	check("count 7 at 3: entry 3, position 4, count 8", records(b, 3) == party and ring(b) == (4, 8),
	      (records(b, 3), ring(b)))
	check("footer: counter 5, magic, size, id 0, CRC", (magic, counter, size, block_id) == (fc.MAGIC, 5, fc.SIZE, 0)
	      and crc == fc.crc16(whole), (hex(magic), counter, hex(size), block_id, hex(crc), hex(fc.crc16(whole))))
	g = ran(nds, True, chunk(40, 4, 29))
	b = g.get("block", bytes(fc.SIZE))
	check("position 29: entry 29, wraps to 0, count 41", records(b, 29) == party and ring(b) == (0, 41),
	      (records(b, 29), ring(b)))
	g = ran(nds, True, chunk(9999, 4, 3))
	b = g.get("block", bytes(fc.SIZE))
	check("count 9,999: nothing added", records(b, 3)[0] == (0, 0) and ring(b) == (3, 9999), (records(b, 3), ring(b)))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
